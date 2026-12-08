# Signing key (do this once, keep it for life)

Android only installs an update if it is signed with the **same key** as the
installed app. Lose the key and the only way forward is to uninstall Krita
Studio (losing its private app data) and install a newly signed one. So:
you create the key on your own computer, you keep the only copies, and GitHub
gets it as an encrypted secret that workflows can use but nobody can read back.

## 1. Create the key

You need `keytool`, which comes with any Java JDK 17+ (for example Eclipse
Temurin from adoptium.net, or the JDK inside Android Studio).

```
keytool -genkeypair -v -keystore krita-studio.p12 -storetype PKCS12 -alias kritastudio -keyalg RSA -keysize 4096 -validity 36500 -dname "CN=Krita Studio"
```

- It asks for a password: use a long random one from your password manager.
  (PKCS12 uses the same password for the store and the key.)
- `-validity 36500` is 100 years; Android checks validity only at install time.
- The `-dname` is public inside every APK, so it says only "Krita Studio".

## 2. Back it up before anything else

Store `krita-studio.p12` **and** its password in two places, for example your
password manager (as an attachment) plus an offline USB stick. Never commit it:
`.gitignore` already blocks `*.p12`, `*.jks` and `*.keystore`.

## 3. Note the certificate fingerprint

```
keytool -list -v -keystore krita-studio.p12 -alias kritastudio
```

Copy the `SHA256:` line (the certificate fingerprint). It is not secret.

## 4. Give it to GitHub

Repo > Settings > Secrets and variables > Actions.

Secrets tab, "New repository secret", three times:

| Name | Value |
|---|---|
| `STUDIO_KEYSTORE_B64` | the keystore as base64 (commands below) |
| `STUDIO_KEYSTORE_PASSWORD` | the password |
| `STUDIO_KEY_ALIAS` | `kritastudio` |

Variables tab, "New repository variable":

| Name | Value |
|---|---|
| `STUDIO_CERT_SHA256` | the SHA256 fingerprint from step 3 |

With that variable set, every build checks it signed with this exact key.

Base64 of the keystore:

- Windows (PowerShell), copies it to the clipboard:
  `[Convert]::ToBase64String([IO.File]::ReadAllBytes("$PWD\krita-studio.p12")) | Set-Clipboard`
- macOS: `base64 -i krita-studio.p12 | pbcopy`
- Linux: `base64 -w0 krita-studio.p12`

Or with the GitHub CLI, without the clipboard:
`gh secret set STUDIO_KEYSTORE_B64 --repo ckamkoff/krita-studio < <(base64 -w0 krita-studio.p12)` (Linux/macOS shells).

## What the workflow does with it

The "Sign" step decodes the keystore into the runner's temp folder with
owner-only permissions, signs with `apksigner` (passwords passed through
environment references, never on the command line), verifies the signature,
checks the fingerprint, and deletes the keystore file. Hosted runners are
discarded after each job.

## If the key is ever exposed

Anyone with it can sign an APK that Android accepts as an update to Krita
Studio. Android's key rotation (APK Signature Scheme v3 lineage) can move to a
new key; ask for help before doing it, it is easy to get wrong.
