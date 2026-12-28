# Releasing

**A release**

1. Raise `versionName` and `versionCode` in `app/build.gradle.kts`. The code has to grow with every release, or Android refuses the update.
2. If containers are built differently, look whether `Upgrade.kt` has its step, and try the upgrade of an old container.
3. Get it onto `main`, wait for the build, then `git tag v0.1.0 && git push origin v0.1.0`.
4. GitHub builds everything anew, signs the APK and makes a draft of the release. Install that APK over the last release, look at the notes, publish.

Started by hand (Actions › Release › Run workflow) it only builds.

**The key.** Lost, no phone with Droidmony can ever be updated again; in other hands, anybody can make updates. So it lies outside of this repository, with a copy in another place. `local.env` names it for builds on the computer. For GitHub, `sh tools/secrets.sh` stores it once as the secrets `DROIDMONY_KEY` and `DROIDMONY_KEY_PASS`. Only the job that signs sees them. `tools/key.sha256` is its certificate, and `tools/sign.sh` refuses any other.

**GitHub's settings** are made by `sh tools/github.sh`: labels, merging, which actions may run, warnings about dependencies. Private reports, the protection of `main` and of tags and the search for secrets only exist for public repositories: run it again right after making the repository public.
