# Security Policy

## Reporting a vulnerability

Do not open a public issue for a security problem.

Report it privately through GitHub: open the Security tab of the repository and choose "Report a vulnerability", or go to https://github.com/damiandaniel/Noco/security/advisories/new.

Include:

- the component (`noco-wm`, `noco-panel`, `noco-launcher`, `noco-notifyd`, `noco-screenshot`) and the version or commit
- what an attacker can do, and what they need in order to do it
- steps to reproduce, ideally a small program or script. Reproducing under `Xvfb` is fine.
- the relevant part of `noco.conf`, if it matters

The report is acknowledged, fixed privately, and published as a security advisory together with the fix. Reporters are credited unless they prefer not to be.

## What counts as a vulnerability

Noco runs with the privileges of the user and has no setuid parts. It does handle input from other programs on the same X server and the same D-Bus session bus, and from files. These count:

- a crash, hang or memory corruption in a Noco program caused by another program's windows, properties, events or notifications
- a way to make Noco run a command the user did not configure
- files created with the wrong permissions or in the wrong place, such as screenshots, window thumbnails or the configuration
- loss or corruption of the configuration file by Noco

These do not count:

- Anything another program on the same X server can do by itself. X11 gives every client access to the keyboard, the screen and every window. That is a property of X11, not of Noco.
- Commands in `noco.conf`. The configuration is trusted and its commands run as the user by design.

## Supported versions

The latest release and the `master` branch receive security fixes. Older releases do not.
