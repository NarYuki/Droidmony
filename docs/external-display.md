# Use the HarmonyOS desktop on a monitor

[简体中文](external-display.zh.md)

The MateBook Pro container can show its desktop on a display where Android allows apps to open their own windows. For HDMI, the phone and the USB-C adapter or dock must support video output.

1. Tap the name of the container. Under **System → External display**, select **Use Android** or **Touchpad**. This setting is off by default, including for a new copy of a container.
2. Connect one display. Wireless displays count too. If several displays are available, Droidmony will not pick one for you.
3. If Android asks to mirror the phone, confirm only if the display is trusted. It can briefly show what is on the phone. On a Xiaomi 14 with Android 16 the monitor became available to apps after confirmation. Check for its name under **External display**.
4. Start the container. You can also connect the display while the desktop is visible. If Droidmony is in the background, open the running container. Disconnect to bring the desktop back to the phone.

## Controls

- **Use Android** leaves the phone free for other apps. Click inside the HarmonyOS window to direct keyboard input there.
- **Touchpad** moves the pointer with one finger. Tap to click, hold and move to drag, scroll with two fingers or tap with two fingers to right-click. Tap **Keyboard** for the movable keyboard.
- **Rotate** sets the phone to **Auto**, **Landscape** or **Portrait**. Droidmony remembers the choice. Turning the touchpad ends a drag and leaves the desktop in place.
- Closing the touchpad leaves the desktop on the monitor. Open the touchpad again from the running notification or **System**.

## Resolution

For sharp text, connect the monitor before startup and leave the resolution limit on **Auto**. The desktop takes the size of the external window in pixels. The other settings limit its height and keep the aspect ratio. The touchpad shows the desktop resolution.

With external display enabled, starting on the phone reserves the last external window size, or 1920 × 1080 the first time. This can leave bars on the phone. Turn the feature off and start the container again to use the phone's window size.

The desktop keeps its size until shutdown. If another monitor shows black bars or blurred text, save your work, switch the container off and start it again with that monitor connected.

Android manages the video output. HarmonyOS has one desktop. You cannot place separate HarmonyOS windows on the phone and the monitor.
