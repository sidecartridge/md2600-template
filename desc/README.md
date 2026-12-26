# The app's descriptor

Booster lists, installs and updates an app from its descriptor: one JSON object per app, in a
catalogue. `build.sh` writes this app's descriptor, `dist/<app_uuid>.json`, beside its UF2.

- `app.json`: this app's descriptor, with the placeholders `build.sh` fills in. Edit it for your
  app.
- `app.json.template`: every field as a placeholder, to start an `app.json` from.

They follow the Atari ST's templates (md-framebuffer-template and md-microfirmware-template,
`desc/`). The difference: here `binary` is a placeholder too, because where a 2600 app's binary
is published is decided per app (the ST templates fix their own address).

## The fields

| Field | What it is | In `app.json` |
| --- | --- | --- |
| `uuid` | The app's UUID, 36 characters, lower case (for example `123e4567-e89b-12d3-a456-426614174000`). Booster selects the app by it, and the firmware is built with the same one (`APP_UUID_KEY`) | `<APP_UUID>`, filled by `build.sh` from its third argument |
| `name` | The name Booster shows | yours |
| `description` | One sentence on what the app does | yours |
| `image` | The address of a picture of the app, 256 x 256 PNG | yours |
| `tags` | Words that sort the app in the catalogue (for example `"Game"`, `"Demo"`, `"Utility"`) | yours |
| `devices` | The machines the app runs on: `"2600"` for a 2600 app. Booster shows it and filters nothing by it | `"2600"` |
| `binary` | The address the UF2 is downloaded from | `<APP_BINARY_URL>`, filled by `build.sh` from `APP_BINARY_URL` (by default the UF2's file name, `<app_uuid>-<version>.uf2`) |
| `md5` | The UF2's MD5: Booster checks the download against it | `<BINARY_MD5_HASH>`, filled by `build.sh` |
| `version` | The app's version, `version.txt`'s (for example `v1.0.0`) | `<APP_VERSION>`, filled by `build.sh` |

## Making your app's descriptor

1. Copy `app.json.template` over `app.json`, or edit `app.json` as it is.
2. Fill in `name`, `description`, `image`, `tags` and `devices`. Leave `<APP_UUID>`,
   `<APP_BINARY_URL>`, `<BINARY_MD5_HASH>` and `<APP_VERSION>` as they are: `build.sh` fills them
   in.
3. Build: `APP_BINARY_URL=https://<where it will be>/<app_uuid>-<version>.uf2 ./build.sh
   sidecartridge_vcs_16mb_rp2350b release <app_uuid>`. The result is in `dist/`.

The developer API's DEV APP, `44444444-4444-4444-8444-444444444444`, needs no descriptor of its
own: its entry comes from Booster's catalogue, and `make deploy` sends only the UF2.
