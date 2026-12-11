Use the remote Docker connection when possible to save RAM on the Mac.

Work on `development`. Promote only the tested release source to `main`. Keep local builds, development captures and unfinished changes out of `main`.

Publish Terra Diver Enhanced Edition with the stable release workflow on `main`. Use one public release across Windows, macOS and Linux. Prepare and test packages privately on development branches. Coordinate changes to the public download and launcher update manifest with the promotion to `main`.

When releasing an engine update, retain replay verification for older releases and test the new engine on the private verifier before publishing. See `online/README.md` for the release inventory and playback checks.
