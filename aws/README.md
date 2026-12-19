# Connecting Smart Fan to Alexa

Use one AWS IoT Core thing, its classic shadow and one linked Amazon account. The local button demo works without these steps.

## 1. Prepare the ESP32-S3

1. In AWS IoT Core, create a thing and an active device certificate. Attach the certificate to the thing. Keep the private key on your computer.
2. In a private copy of [device-policy.json](device-policy.json), replace `REGION`, `ACCOUNT_ID` and `THING_NAME`. Attach this IoT policy to the certificate. The MQTT client ID must equal the thing name.
3. Copy [settings.example.h](../include/settings.example.h) to `include/settings.local.h`. Enter the Wi-Fi name, password, thing name and the AWS IoT data endpoint hostname. Omit the scheme, port and any trailing slash.
4. Place the device certificate and private key in `certs/client.crt` and `certs/client.key` at the project root. Both files must contain PEM text. Never commit these files or distribute the configured firmware. It contains the key and Wi-Fi credentials.
5. Run `pio run -e lab3_s3_aws` to build. When the configured firmware runs, check the serial monitor for clock sync or MQTT errors, then look for `Subscribed to fan shadow` and `Shadow update accepted`. Press a button to confirm the shadow changes.

The board uses TLS on port 8883 and needs network time. It subscribes to the shadow update delta, accepted and rejected topics. It publishes its actual selection as both desired and reported after reconnecting, so a stale command cannot restart the fan on boot. During normal operation it confirms remote changes through reported state. It refreshes that state every 45 seconds.

## 2. Set up Lambda

Use a Python 3.12 Lambda function in an Alexa-supported region. Keep the IoT thing and function in the same region. Deploy [lambda_function.py](lambda/lambda_function.py) at the root of the package and set the handler to `lambda_function.lambda_handler`. Allow at least eight seconds for the function and keep outbound HTTPS available.

Give its execution role basic logging permissions and a filled-in copy of [lambda-policy.json](lambda-policy.json). This grants access to just the fan shadow. Never log incoming directives or bearer tokens.

| Environment variable | Value |
| --- | --- |
| `THING_NAME` | Same thing name as the board |
| `IOT_ENDPOINT` | Same AWS IoT data hostname |
| `LWA_CLIENT_ID` | Web client ID from the Login with Amazon security profile |
| `LWA_USER_ID` | The allowed account’s `user_id` from the [Amazon profile response](https://www.developer.amazon.com/docs/login-with-amazon/customer-profile-other-platforms-cbl-docs.html) for that client |

Use a private Login with Amazon sign-in with the same security profile to obtain the user ID. An email address or the Alexa skill ID will not work in this field. The function checks both the client and the account before reading or changing the shadow.

## 3. Link the skill

1. Create an Alexa Smart Home skill using API v3. Add its skill ID to the Lambda **Alexa Smart Home** trigger and use the function ARN as the skill endpoint.
2. Configure [authorization code linking](https://developer.amazon.com/en-US/docs/alexa/account-linking/configure-authorization-code-grant.html) with the Login with Amazon client ID and secret. Register the Alexa redirect URLs in that security profile. For the North America endpoints use `https://www.amazon.com/ap/oa` for authorization and `https://api.amazon.com/auth/o2/token` for tokens. Request the `profile` scope.
3. Enable testing, link the allowed account and discover **Smart Fan**. The skill supports setting and adjusting the power level and requesting state. Reports older than 90 seconds mark the endpoint unreachable. A speed change waits for the board to confirm it.
4. Run the [three handout checks](../README.md#lab-demo) and the final button check. In the shadow, `powerlevel` is lowercase. In the Alexa directive, `powerLevel` uses an uppercase L.

### Optional Alexa event grant

The lab demo uses synchronous replies and on-demand state reports. It does not send proactive events. If enabling event gateway access for the handout’s `AcceptGrant` exercise, configure it **before** linking the account.

Use the skill’s [event gateway credentials](https://developer.amazon.com/en-US/docs/alexa/smarthome/authenticate-a-customer-permissions.html) for `EVENT_CLIENT_ID` and `EVENT_CLIENT_SECRET`. Set `EVENT_TOKEN_PARAMETER` to a dedicated Parameter Store path such as `/lab3/fan/alexa`. Allow the role `ssm:PutParameter` on only `arn:aws:ssm:REGION:ACCOUNT_ID:parameter/lab3/fan/alexa`. The function exchanges the grant and saves the single user’s tokens as a [SecureString](https://docs.aws.amazon.com/systems-manager/latest/userguide/secure-string-parameter-kms-encryption.html). If the exchange or write fails, the grant fails.

See [AWS shadow topics](https://docs.aws.amazon.com/iot/latest/developerguide/device-shadow-mqtt.html) and the [Alexa power level interface](https://developer.amazon.com/en-US/docs/alexa/device-apis/alexa-powerlevelcontroller.html) for the message formats.
