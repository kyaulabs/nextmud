# NextMUD terminal colors

## Choose a palette

Use the **classic DOS** profile for traditional ANSI art that assumes black at slot 0 and white at slot 15. The sample uses an idealized 16-color PC RGBI palette in ANSI order. It retains the conventional brown entry. The [PC palette reference](https://book.martypc.net/appendices/video/palettes) describes these colors.

Use **NextMUD Dark** for charcoal or **NextMUD Light** for vellum when displaying text. All 16 slots are tuned to read on their profile's default background. In these profiles, “black” and “white” are slot names. They are deliberately remapped to legible neutrals. Preserve the default background for text. Arbitrary foreground/background pairs may have much lower contrast. Use the classic profile when exact legacy shading matters.

## Install

- In a browser client built on xterm.js, set the terminal theme to the parsed contents of dark/xterm.json, light/xterm.json or xterm-classic.json. The keys follow the [ITheme interface](https://xtermjs.org/docs/api/terminal/interfaces/itheme/).
- For Windows Terminal, copy the desired objects from windows-terminal-schemes.json into the existing schemes array, then select the corresponding scheme in the desired profile. Preserve unrelated settings. See [Windows Terminal color schemes](https://learn.microsoft.com/en-us/windows/terminal/customize-settings/color-schemes).
- For another client, use ansi-16.csv. It contains each slot's name, foreground SGR number, background SGR number, hex value, default surface and measured foreground contrast. The ratios use the relative luminance of the sRGB colors and are shown to two decimals.

## Test the client

Open sgr-test.ans in an ANSI-aware client. The left column uses codes 30 through 37. The right uses 90 through 97. Their background equivalents are 40 through 47 and 100 through 107. See [SGR sequences](https://learn.microsoft.com/en-us/windows/console/console-virtual-terminal-sequences#text-formatting).

Try sgr-test-legacy.ans if the client handles bright colors with bold plus 30 through 37. Some emulators keep weight and brightness separate. Confirm the result in the target client.

The welcome files use ordinary ASCII glyphs, actual ESC bytes and CRLF line endings. Each line fits inside 80 columns. Standard and legacy variants issue the same commands in both theme folders. A client's palette supplies the color differences. Send the file contents as bytes. Keep ESC[0m resets intact. The plain welcome-ascii.txt needs no ANSI interpretation.

The classic profile is intended for the original appearance of BBS art. Themed profiles use the same numeric positions with different RGB values. No Telnet server is needed for the website's local demo.
