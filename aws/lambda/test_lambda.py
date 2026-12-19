"""Local tests with in-memory Login with Amazon and IoT responses."""

import io
import json
import os
import subprocess
import unittest
from unittest.mock import patch

import lambda_function as fan


def response(data):
    body = io.BytesIO(json.dumps(data).encode())
    body.status = 200
    return body


def shadow(level, desired=None, age=1):
    return {"payload": response({
        "state": {"reported": {"powerlevel": level},
                  "desired": {"powerlevel": level if desired is None else desired}},
        "version": 8, "timestamp": 1000,
        "metadata": {"reported": {"powerlevel": {"timestamp": 1000 - age}}},
    })}


class FanTests(unittest.TestCase):
    def setUp(self):
        self.enterContext(patch.dict(os.environ, LWA_CLIENT_ID="test-client",
                                    LWA_USER_ID="test-user", THING_NAME="test-fan"))
        self.enterContext(patch.object(fan.time, "sleep"))
        self.iot = self.enterContext(patch.object(fan, "iot")).return_value
        self.login = self.enterContext(patch.object(fan, "HTTPSConnection")).return_value
        self.login.getresponse.side_effect = [
            response({"aud": "test-client"}), response({"user_id": "test-user"})]
        self.scope = {"type": "BearerToken", "token": "simulated-access"}

    def call(self, name, payload, endpoint=fan.ENDPOINT):
        namespace = {"Discover": "Alexa.Discovery", "AcceptGrant": "Alexa.Authorization",
                     "ReportState": "Alexa"}.get(name, fan.POWER)
        header = {"namespace": namespace, "name": name, "payloadVersion": "3"}
        request = {"header": header, "payload": payload}
        if name not in ("Discover", "AcceptGrant"):
            header["correlationToken"] = "test-id"
            request["endpoint"] = {"endpointId": endpoint, "scope": self.scope}
        result = fan.lambda_handler({"directive": request}, None)
        self.assertNotIn(self.scope["token"], json.dumps(result))
        if name not in ("Discover", "AcceptGrant"):
            self.assertEqual(result["event"]["header"]["correlationToken"], "test-id")
        return result

    def test_discovery(self):
        result = self.call("Discover", {"scope": self.scope})
        self.assertEqual(result["event"]["header"]["name"], "Discover.Response")
        devices = result["event"]["payload"]["endpoints"]
        self.assertEqual([d["endpointId"] for d in devices], [fan.ENDPOINT])
        self.assertTrue(devices[0]["capabilities"][1]["properties"]["retrievable"])
        self.assertEqual(devices[0]["capabilities"][2]["interface"], fan.HEALTH)

    def test_grant_exchange(self):
        self.login.getresponse.side_effect = [
            response({"aud": "test-client"}), response({"user_id": "test-user"}),
            response({"access_token": "test-access", "refresh_token": "test-refresh",
                      "expires_in": 3600})]
        payload = {"grantee": self.scope, "grant": {"type": "OAuth2.AuthorizationCode",
                                                    "code": "test-code"}}
        with patch.dict(os.environ, EVENT_CLIENT_ID="event-client", EVENT_CLIENT_SECRET="dummy",
                        EVENT_TOKEN_PARAMETER="/example"), patch.object(fan, "store_grant") as store:
            result = self.call("AcceptGrant", payload)
        self.assertEqual(result["event"]["header"]["name"], "AcceptGrant.Response")
        self.assertNotIn("correlationToken", result["event"]["header"])
        self.assertNotIn("test-refresh", json.dumps(result))
        self.assertEqual(store.call_args.args[0]["user_id"], "test-user")

    def test_no_grant(self):
        result = self.call("AcceptGrant", {"grantee": self.scope})
        self.assertEqual(result["event"]["header"]["namespace"], "Alexa.Authorization")
        self.assertEqual(result["event"]["payload"]["type"], "ACCEPT_GRANT_FAILED")

    def test_reject_wrong_app(self):
        self.login.getresponse.return_value = response({"aud": "other"})
        self.login.getresponse.side_effect = None
        result = self.call("Discover", {"scope": self.scope})
        self.assertEqual(result["event"]["payload"]["type"], "INVALID_AUTHORIZATION_CREDENTIAL")

    def test_reject_wrong_user(self):
        os.environ["LWA_USER_ID"] = "someone-else"
        result = self.call("SetPowerLevel", {"powerLevel": 100})
        self.assertEqual(result["event"]["payload"]["type"], "INSUFFICIENT_PERMISSIONS")
        self.iot.get_thing_shadow.assert_not_called()
        self.iot.update_thing_shadow.assert_not_called()

    def test_reject_other_fan(self):
        result = self.call("SetPowerLevel", {"powerLevel": 100}, endpoint="unknown")
        self.assertEqual(result["event"]["payload"]["type"], "NO_SUCH_ENDPOINT")
        self.iot.update_thing_shadow.assert_not_called()

    def test_chapter_example_waits_for_reported_66(self):
        self.iot.get_thing_shadow.side_effect = [shadow(0), shadow(0, 66), shadow(66)]
        result = self.call("SetPowerLevel", {"powerLevel": 50})
        update = self.iot.update_thing_shadow.call_args.kwargs
        self.assertEqual(update["thingName"], "test-fan")
        self.assertEqual(json.loads(update["payload"]),
                         {"version": 8, "state": {"desired": {"powerlevel": 66}}})
        self.assertEqual(result["event"]["header"]["name"], "Response")
        self.assertEqual(result["context"]["properties"][0]["value"], 66)

    def test_shadow_write_alone_does_not_confirm_motion(self):
        self.iot.get_thing_shadow.side_effect = [shadow(0), shadow(0, 33)]
        with patch.object(fan.time, "monotonic", side_effect=[0, 1, 2, 6]):
            result = self.call("SetPowerLevel", {"powerLevel": 33})
        self.assertEqual(result["event"]["payload"]["type"], "ENDPOINT_UNREACHABLE")

    @unittest.skipUnless(os.environ.get("FAN_SIMULATOR"), "Run sh tests/run.sh for the C simulator")
    def test_alexa_to_relay_and_back(self):
        self.iot.get_thing_shadow.return_value = shadow(0)
        board = {}

        def forward(thingName, payload):
            message = json.loads(payload)
            delta = {"version": message["version"] + 1, "state": message["state"]["desired"]}
            output = subprocess.check_output(
                [os.environ["FAN_SIMULATOR"], json.dumps(delta)], text=True)
            board.update(json.loads(output))
            actual = board["update"]["state"]["reported"]["powerlevel"]
            self.iot.get_thing_shadow.return_value = shadow(actual, delta["state"]["powerlevel"])
            return {"payload": response({})}

        self.iot.update_thing_shadow.side_effect = forward
        result = self.call("SetPowerLevel", {"powerLevel": 50})
        self.assertEqual(board["relay_mask"], 2)
        self.assertEqual(result["context"]["properties"][0]["value"], 66)

    def test_adjust_down_one_step(self):
        self.iot.get_thing_shadow.side_effect = [shadow(66), shadow(33)]
        result = self.call("AdjustPowerLevel", {"powerLevelDelta": -5})
        self.assertEqual(result["context"]["properties"][0]["value"], 33)

    def test_state_uses_reported_value(self):
        self.iot.get_thing_shadow.return_value = shadow(33, 100)
        result = self.call("ReportState", {})
        self.assertEqual(result["event"]["header"]["name"], "StateReport")
        self.assertEqual(result["context"]["properties"][0]["value"], 33)
        self.assertEqual(result["context"]["properties"][1]["value"]["value"], "OK")
        self.iot.update_thing_shadow.assert_not_called()

    def test_stale_state_marks_fan_unreachable(self):
        self.iot.get_thing_shadow.return_value = shadow(66, age=91)
        result = self.call("ReportState", {})
        self.assertEqual(result["context"]["properties"][1]["value"]["value"], "UNREACHABLE")
        self.iot.update_thing_shadow.assert_not_called()

    def test_invalid_command(self):
        self.iot.get_thing_shadow.return_value = shadow(33)
        result = self.call("SetPowerLevel", {"powerLevel": True})
        self.assertEqual(result["event"]["payload"]["type"], "INVALID_VALUE")
        self.iot.update_thing_shadow.assert_not_called()

    def test_stale_reading(self):
        self.iot.get_thing_shadow.return_value = shadow(0, age=91)
        result = self.call("SetPowerLevel", {"powerLevel": 100})
        self.assertEqual(result["event"]["payload"]["type"], "ENDPOINT_UNREACHABLE")
        self.iot.update_thing_shadow.assert_not_called()

    def test_level_boundaries(self):
        for value, expected in [(0, 0), (1, 33), (33, 33), (34, 66), (66, 66), (67, 100), (100, 100)]:
            self.assertEqual(fan.target_level("SetPowerLevel", {"powerLevel": value}, 0), expected)
        for bad in [-1, 101, True, None, "50"]:
            with self.assertRaises(fan.SkillError):
                fan.target_level("SetPowerLevel", {"powerLevel": bad}, 0)
