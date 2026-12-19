"""Single-user Alexa skill for the Lab 3 fan's classic AWS IoT shadow."""

import json
import os
import time
from contextlib import closing
from datetime import datetime, timezone
from functools import lru_cache
from http.client import HTTPSConnection
from urllib.parse import urlencode
from uuid import uuid4

POWER = "Alexa.PowerLevelController"
HEALTH = "Alexa.EndpointHealth"
ENDPOINT = "lab3-fan"
LEVELS = (0, 33, 66, 100)


class SkillError(Exception):
    """An Alexa error type and a message safe to return to the caller."""


def authorize(scope):
    token = scope.get("token")
    if scope.get("type") != "BearerToken" or not isinstance(token, str) or not token:
        raise SkillError("INVALID_AUTHORIZATION_CREDENTIAL", "Link your Amazon account.")
    client_id = os.environ["LWA_CLIENT_ID"]
    user_id = os.environ["LWA_USER_ID"]
    if not client_id or not user_id:
        raise SkillError("INTERNAL_ERROR", "Configure the lab account first.")

    # Use only the fixed Amazon host. Do not log URLs, tokens or profile data.
    with closing(HTTPSConnection("api.amazon.com", timeout=1.5)) as conn:
        conn.request("GET", "/auth/o2/tokeninfo?" + urlencode({"access_token": token}))
        response = conn.getresponse()
        if response.status != 200 or json.load(response).get("aud") != client_id:
            raise SkillError("INVALID_AUTHORIZATION_CREDENTIAL", "Check account linking.")
        conn.request("GET", "/user/profile", headers={"Authorization": "Bearer " + token})
        response = conn.getresponse()
        if response.status != 200 or json.load(response).get("user_id") != user_id:
            raise SkillError("INSUFFICIENT_PERMISSIONS", "This fan belongs to another account.")


def store_grant(tokens):
    import boto3
    from botocore.config import Config

    config = Config(connect_timeout=1, read_timeout=1, retries={"total_max_attempts": 1})
    boto3.client("ssm", config=config).put_parameter(
        Name=os.environ["EVENT_TOKEN_PARAMETER"], Type="SecureString",
        Value=json.dumps(tokens), Overwrite=True)


def accept_grant(payload):
    # The optional event gateway uses a different client from account linking.
    authorize(payload.get("grantee", {}))
    grant = payload.get("grant", {})
    if (grant.get("type") != "OAuth2.AuthorizationCode" or not grant.get("code")
            or not os.environ.get("EVENT_TOKEN_PARAMETER")):
        raise ValueError("Missing grant or token destination.")
    form = urlencode({"grant_type": "authorization_code", "code": grant["code"],
                      "client_id": os.environ["EVENT_CLIENT_ID"],
                      "client_secret": os.environ["EVENT_CLIENT_SECRET"]})
    with closing(HTTPSConnection("api.amazon.com", timeout=1.5)) as conn:
        conn.request("POST", "/auth/o2/token", body=form,
                     headers={"Content-Type": "application/x-www-form-urlencoded"})
        response = conn.getresponse()
        if response.status != 200:
            raise ValueError("Authorization failed.")
        tokens = json.load(response)
    if not tokens.get("access_token") or not tokens.get("refresh_token"):
        raise ValueError("Incomplete grant.")
    store_grant({"user_id": os.environ["LWA_USER_ID"], "access_token": tokens["access_token"],
                 "refresh_token": tokens["refresh_token"],
                 "expires_at": int(time.time()) + int(tokens["expires_in"])})


def discovery():
    return {"endpoints": [{
        "endpointId": ENDPOINT, "friendlyName": "Smart Fan",
        "manufacturerName": "BCA152", "description": "Three-speed ESP32 fan",
        "displayCategories": ["FAN"],
        "capabilities": [
            {"type": "AlexaInterface", "interface": "Alexa", "version": "3"},
            {"type": "AlexaInterface", "interface": POWER, "version": "3",
             "properties": {"supported": [{"name": "powerLevel"}],
                            "retrievable": True, "proactivelyReported": False}},
            {"type": "AlexaInterface", "interface": HEALTH, "version": "3.1",
             "properties": {"supported": [{"name": "connectivity"}],
                            "retrievable": True, "proactivelyReported": False}},
        ],
    }]}


@lru_cache(maxsize=1)
def iot():
    # AWS Lambda supplies these packages. Offline tests replace this function.
    import boto3
    from botocore.config import Config

    return boto3.client("iot-data", endpoint_url="https://" + os.environ["IOT_ENDPOINT"],
                        config=Config(connect_timeout=1, read_timeout=1,
                                      retries={"total_max_attempts": 1}))


def read_shadow(thing, *, allow_stale=False):
    doc = json.load(iot().get_thing_shadow(thingName=thing)["payload"])
    level = doc.get("state", {}).get("reported", {}).get("powerlevel")
    stamp = doc.get("metadata", {}).get("reported", {}).get("powerlevel", {}).get("timestamp")
    if (type(level) is not int or level not in LEVELS or type(stamp) is not int
            or stamp > doc["timestamp"] or (not allow_stale and doc["timestamp"] - stamp > 90)):
        raise SkillError("ENDPOINT_UNREACHABLE", "No recent fan reading.")
    return doc, level, stamp


def target_level(name, payload, current):
    adjust = name == "AdjustPowerLevel"
    value = payload.get("powerLevelDelta" if adjust else "powerLevel")
    if type(value) is not int or not (-100 if adjust else 0) <= value <= 100:
        raise SkillError("INVALID_VALUE", "Invalid fan setting.")
    requested = max(0, min(100, current + value)) if adjust else value
    target = next(level for level in LEVELS if level >= requested)
    # A small downward adjustment should still drop one physical speed.
    if adjust and value < 0 and target == current and current > 0:
        return LEVELS[LEVELS.index(current) - 1]
    return target


def control(name, payload, deadline):
    thing = os.environ["THING_NAME"]
    doc, current, stamp = read_shadow(thing, allow_stale=name == "ReportState")
    if name == "ReportState":
        return current, stamp, doc["timestamp"] - stamp <= 90
    target = target_level(name, payload, current)
    desired = doc["state"].get("desired", {}).get("powerlevel")
    if current == target and desired in (None, target):
        return current, stamp, True
    if time.monotonic() >= deadline:
        raise SkillError("ENDPOINT_UNREACHABLE", "Not enough time to confirm the command.")

    # Version guard prevents overwriting a newer physical button press.
    update = {"version": doc["version"], "state": {"desired": {"powerlevel": target}}}
    result = iot().update_thing_shadow(thingName=thing, payload=json.dumps(update).encode())
    result["payload"].read()
    while time.monotonic() < deadline:
        time.sleep(0.3)
        doc, actual, stamp = read_shadow(thing)
        if doc["state"].get("desired", {}).get("powerlevel") != target:
            break
        if actual == target:
            return actual, stamp, True
    raise SkillError("ENDPOINT_UNREACHABLE", "The fan did not confirm this speed.")


def lambda_handler(event, context):
    deadline = time.monotonic() + 5
    header = {"namespace": "Alexa", "messageId": str(uuid4()), "payloadVersion": "3"}
    reply = {"header": header, "payload": {}}
    try:
        directive = event["directive"]
        request = directive["header"]
        ns, name = request["namespace"], request["name"]
        payload = directive.get("payload", {})
        if request.get("payloadVersion") != "3":
            raise SkillError("INVALID_DIRECTIVE", "Use Alexa v3.")
        if (ns, name) == ("Alexa.Authorization", "AcceptGrant"):
            header["namespace"] = ns
            accept_grant(payload)
            header["name"] = "AcceptGrant.Response"
            return {"event": reply}
        if (ns, name) == ("Alexa.Discovery", "Discover"):
            authorize(payload.get("scope", {}))
            header.update(namespace=ns, name="Discover.Response")
            reply["payload"] = discovery()
            return {"event": reply}

        header["correlationToken"] = request["correlationToken"]
        endpoint = directive.get("endpoint", {})
        authorize(endpoint.get("scope", {}))
        if endpoint.get("endpointId") != ENDPOINT:
            raise SkillError("NO_SUCH_ENDPOINT", "Unknown fan.")
        reply["endpoint"] = {"endpointId": ENDPOINT}
        if (ns, name) not in ((POWER, "SetPowerLevel"), (POWER, "AdjustPowerLevel"),
                              ("Alexa", "ReportState")):
            raise SkillError("INVALID_DIRECTIVE", "Unsupported fan command.")
        level, stamp, online = control(name, payload, deadline)
        header["name"] = "StateReport" if name == "ReportState" else "Response"
        sample = datetime.fromtimestamp(stamp, timezone.utc).strftime("%Y-%m-%dT%H:%M:%S.000Z")
        attribute = {"namespace": POWER, "name": "powerLevel", "value": level,
                     "timeOfSample": sample, "uncertaintyInMilliseconds": 1000}
        health = {"namespace": HEALTH, "name": "connectivity",
                  "value": {"value": "OK" if online else "UNREACHABLE"},
                  "timeOfSample": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%S.000Z"),
                  "uncertaintyInMilliseconds": 1000}
        return {"event": reply, "context": {"properties": [attribute, health]}}
    except SkillError as error:
        kind, message = error.args
    except Exception:
        # Never forward SDK or authentication exception details.
        kind, message = "INTERNAL_ERROR", "Unable to process the fan request."
    if header["namespace"] == "Alexa.Authorization":
        kind, message = "ACCEPT_GRANT_FAILED", "Unable to process the event grant."
    header["name"] = "ErrorResponse"
    reply["payload"] = {"type": kind, "message": message}
    return {"event": reply}
