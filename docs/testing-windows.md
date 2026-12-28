# Checks only a person can do on Windows

The tests cover menu state, notification text, dialog options, region mapping, the registry entries and window hit
testing without showing anything on the desktop. Run these by hand before a Windows release.

## Tray and badge

- [ ] The icon appears in the notification area; a click shows or hides the window, a right click opens the menu.
- [ ] The icon comes back after Explorer is restarted.
- [ ] Unread messages put a number on the icon and on the taskbar button, also after the window was hidden to the tray.
- [ ] The monochrome icon is readable on a light and on a dark taskbar.

## Notifications

- [ ] A new message shows a notification with the sender's picture, and a click opens that conversation.
- [ ] With "Anti-peeking" on or the app locked, the notification shows no name, text or picture.
- [ ] Only the app's own sound plays. Nothing appears while Do not disturb is on.
- [ ] Several messages in a row leave one notification on screen, not a queue. After a click nothing else appears.
- [ ] A busy group notifies again only after 10 seconds, then 20, 40 and 80, until the chat is opened.
- [ ] Only the newest notification stays in the notification centre, and a click on it opens its conversation.

## Files, screenshots, printing

- [ ] Attach, save as and choose folder open the Windows dialog in front of the window, which stays responsive.
- [ ] A region screenshot covers every monitor, also with different scaling, and Esc cancels it.
- [ ] The cut picture matches the selected area on each monitor.
- [ ] Printing a picture works on a real printer and on "Microsoft Print to PDF"; cancelling shows no error.

## Video and sound

- [ ] A video in a chat plays with picture and sound, both an H.264 and an H.265 one.
- [ ] A video sent in a group downloads and plays, and a file sent in a chat downloads and opens. If one fails,
      `nola.log` names the host it was sent to.
- [ ] With "Shrink saved videos" on and the charger plugged in, the amount shown under Settings, Data goes down after a
      while, and shrunk videos still play, seek and keep their orientation.
- [ ] A voice message plays, and recording one works.

## Start with the system

- [ ] Turning the setting on starts the app at the next sign-in.
- [ ] After disabling it in Task Manager the setting shows as off; turning it on again works.

## Appearance and window

- [ ] With the theme set to "System", changing Windows between light and dark, or changing the accent colour, updates
      the app without a restart.
- [ ] On the first start, and after starting with a saved position at the top of the screen, the whole title bar with its
      three buttons is visible.
- [ ] Scrolling a long chat with a mouse wheel stops with the wheel, and with a touchpad follows the fingers. Try all three
      choices under "Kiểu cuộn" in the appearance settings.
- [ ] With the custom title bar: the window has a shadow, resizes from every edge, snaps to screen edges, and hovering
      the maximize button shows the snap layouts on Windows 11.
- [ ] Maximized, nothing is cut off and the taskbar stays visible, also on a second monitor and when the app starts
      maximized.
