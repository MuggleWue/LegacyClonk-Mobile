# Releases

`AppVersion.txt` holds the version of the app, for example `1.0.0`. It is separate from the version of the
engine in `src/C4Version.h`, which decides who can play together. The apps for all systems have to take their
version from this file; Android also gets a version code from it (`tools/release/version.sh --code`, 1.2.3 becomes 10203).

A new version on `master` starts two workflows. Both can also be started by hand on the Actions page.

| Workflow | Result |
| --- | --- |
| App release | Draft release with the package for SailfishOS, and the unsigned app for Android as an artifact |
| TestFlight | App for iPhone and iPad in TestFlight, and unsigned as an artifact |

They expect these builds:

| System | Command | Result |
| --- | --- | --- |
| Android | `cd android && ./gradlew assembleRelease` | `android/app/build/outputs/apk/release/app-release-unsigned.apk` |
| SailfishOS | `tools/sailfishos/build.sh` | `build/sailfishos/harbour-legacyclonk-<version>-1.aarch64.rpm` |
| iOS, iPadOS | `tools/ios/build.sh device --archive` | `build/ios/LegacyClonk.xcarchive` |

## Publishing on GitHub

1. Raise the version in `AppVersion.txt` and merge it into `master`.
2. Wait for the workflow "App release" and download its artifact `LegacyClonk-Android-unsigned`.
3. Sign the app (see below) and add `LegacyClonk-<version>.apk` to the draft release.
4. Install the app over the previous version on a device, then publish the draft. This creates the tag `v<version>`.

A second run for the same version replaces the draft, including an app that was added to it. A version that is
published cannot be built again; raise the version instead.

## Signing the app for Android

Android only installs an update that is signed with the same key as the installed app. If the key is lost, nobody can
update anymore. Key and password are not in the repository and must never get there, nor into logs.

```sh
export ANDROID_KEYSTORE=/path/to/legacyclonk-release.p12
export ANDROID_KEYSTORE_PASSWORD="$(cat /path/to/password.txt)"
tools/release/sign_apk.sh app-release-unsigned.apk LegacyClonk-<version>.apk
```

The script needs the build tools of the Android SDK (`ANDROID_HOME` or `ANDROID_BUILD_TOOLS`). It refuses debug builds,
apps with another version than `AppVersion.txt` and other keys than the one in `tools/release/release_key.sha256`.

## TestFlight

`tools/ios/upload.sh` signs the app and sends it to App Store Connect. Apple keeps the certificate, so there is none to
store or renew. Set up once:

1. Create the identifier of the app in the developer account and an app with it in App Store Connect.
2. Create a team key for the App Store Connect API with the role **Admin**; other roles may not sign. A key works for
   all apps of the account.
3. In the settings of the repository, create the environment `Apple Dev`, allow only the branch `master` to use it, and
   add these secrets: `APPLE_TEAM_ID`, `APPSTORE_KEY_ID`, `APPSTORE_ISSUER_ID` and `APPSTORE_KEY_P8` (the content of the
   `.p8` file).

Without the secrets, the workflow only builds the app, shows a warning and sends nothing. The artifact
`LegacyClonk-iOS-unsigned` has to be signed with an Apple account before it can be installed. GitHub cancels a job when it finds no free
machine with Xcode 27; run it again or start the workflow by hand with the runner `macos-26`. A version in TestFlight
lasts 90 days.
