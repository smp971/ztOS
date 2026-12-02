# Android folder

A Start shortcut opens a touch-friendly folder of Waydroid applications using
the ztOS SDK. It includes Android Settings and Files, which Waydroid hides from
the host's flat application list. The catalogue refreshes every five seconds;
installed and removed Android launcher entries appear and disappear accordingly.

Only validated package IDs from `waydroid.*.desktop` are passed as a separate
argument to `ztos-waydroid-launch`. Desktop `Exec` commands and actions are never
executed. Launching uses the existing readiness, unfreeze and visible-window
checks. Failed launches show a retry message without closing the folder.

The accepted Note9 installation pins this app in Start as **Android**, with a
folder icon. A fresh base image includes the folder app; its Waydroid kernel,
matched peripheral kit and Android images must still be provisioned separately.
