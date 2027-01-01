# NextMUD website

Open offline.html for a self-contained browser preview. Use index.html with site.css, tokens.css, site.js, fonts, assets, icons, light and dark when editing or hosting. This is a static site with no server-side dependency.

The preview and editable site share the same screens. Edit the source files for production. Changes to those files do not automatically update the standalone snapshot.

## Navigation

- #home shows the landing page.
- #play opens the local terminal. Go east, take key, west, unlock gate, then north. Try the shore to the west for a clue. The arrow keys recall commands.
- #guide filters the command guide.
- #style displays the active colors, fonts, buttons and icon set.
- Unknown page names show the dead-end screen.

## Integration

1. Start from index.html. Use the theme switch in the header. The site reads the browser preference on first load and remembers a selection when storage is available.
2. Keep data-theme on the document root for consistent palettes. tokens.css holds both sets of variables. In the interface, --nm-gold fills the primary action, --nm-onaccent sets its text and --nm-pine marks secondary actions. --nm-red is the signature red of the dragon.
3. Adjust the sample copy, room data and navigation for the real application. The local four-room quest runs entirely in memory. The site does not connect to a game service. No account credentials are requested.
4. Supply your actual canonical URL and an absolute og:image URL before sharing a deployed page. The two assets/share images are 1200 by 630. Adjust the manifests if the hosted path changes. Keep the font license files with the WOFF2 files.
5. Review the layout in the intended client. 07-Interface includes desktop and mobile references at 1440 and 390 CSS pixels.

The local demo is self-contained and has no multiplayer backend or live Telnet connection. Browser and standalone app icon support depends on the host environment.
