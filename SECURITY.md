# Security policy

## Reporting a vulnerability

Do not publish API keys, Wi-Fi credentials, private images/audio, device identifiers, or exploit details in a public issue. Contact the repository maintainer privately and include a concise impact description and reproduction steps.

## Maintainer checklist before publishing or distributing a build

- Confirm `local.properties`, keystores, signing credentials, and private configuration are not committed.
- Do not place production API keys in Gradle properties, environment variables used for a public build, or Android `BuildConfig` values. Values compiled into an APK are extractable.
- Replace the firmware's prototype access-point password before field use.
- Keep the ESP32 HTTP endpoint on a trusted local network; review the cleartext HTTP requirement before changing network exposure.
- Review recording consent, image/audio retention, and AI-provider data handling.
- Revoke any credential that may have been committed or included in a shared archive.
