# Third-party components

ActionPanel dynamically links Qt 6.8.3 (Core, Gui, Widgets, Network, WebSockets, Svg) from the Qt Project / The Qt Company and contributors. Qt Test is used for development tests and is not required by the application package.

Qt is available under LGPL v3 and other applicable component licenses. License texts are in `licenses/`. Qt source corresponding to the SDK used here is available at:

- https://download.qt.io/archive/qt/6.8/6.8.3/submodules/qtbase-everywhere-src-6.8.3.tar.xz
- https://code.qt.io/cgit/qt/qtbase.git/tag/?h=v6.8.3
- https://download.qt.io/archive/qt/6.8/6.8.3/submodules/qtsvg-everywhere-src-6.8.3.tar.xz
- https://code.qt.io/cgit/qt/qtsvg.git/tag/?h=v6.8.3
- https://download.qt.io/archive/qt/6.8/6.8.3/submodules/qtwebsockets-everywhere-src-6.8.3.tar.xz
- https://code.qt.io/cgit/qt/qtwebsockets.git/tag/?h=v6.8.3

Qt DLLs remain separate and can be replaced by compatible builds. No Quicker binaries or source files are included.

The Windows deployment includes Microsoft Visual C++ 2022 runtime DLLs from the installed Microsoft Build Tools redistributable directory. Microsoft runtime information: https://learn.microsoft.com/cpp/windows/latest-supported-vc-redist

Font Awesome 4.7.0 by Dave Gandy (Copyright Dave Gandy 2016) supplies the embedded badge icon font, licensed under SIL OFL 1.1. The icon name/codepoint map is extracted from its MIT-licensed CSS. License texts: `licenses/Font-Awesome-OFL-1.1.txt` and `licenses/Font-Awesome-MIT.txt`. Unmodified font source: https://github.com/FortAwesome/Font-Awesome/tree/v4.7.0/fonts ; CSS source: https://github.com/FortAwesome/Font-Awesome/blob/v4.7.0/css/font-awesome.css . The font and map are compiled into the application; no system font installation is performed.

## Vector icon picker

The embedded Light face comes from [lucide-static 1.98.0](https://www.npmjs.com/package/lucide-static/v/1.98.0). Copyright © 2026 Lucide Icons and Contributors. The [Lucide license](licenses/Lucide.txt) includes the ISC and Feather notices. The embedded Solid, Regular and Brands faces come from [Font Awesome Free 6.7.2](https://www.npmjs.com/package/@fortawesome/fontawesome-free/v/6.7.2). Copyright © 2024 Fonticons, Inc. The [Font Awesome Free license](licenses/Font-Awesome-Free.txt) covers fonts under SIL OFL 1.1 and code under MIT.

All four TTF files are unmodified. The compact name and code point index derives from the Lucide code point map and Font Awesome Free family metadata. It groups alternate names, converts names to PascalCase and adds a style prefix. No font installation or online access is required.

## Search data

The offline English–Chinese index in search-data/english.apd is generated from [ECDICT](https://github.com/skywind3000/ECDICT/tree/39cfb9672c0906b63569e0453c2e6abfb9ab182a) by Linwei and contributors. The MIT license is included in licenses/ECDICT-MIT.txt. The index contains printable ASCII headwords with Chinese translations and optional phonetics. It folds case for lookup and groups records into compressed blocks.

The manual index in search-data/manual.tsv lists titles, sections and page identifiers from the [public Quicker manual](https://getquicker.net/KC/Manual). Selecting a topic opens its original page on getquicker.net.

To regenerate the bundled data, save the manual table of contents as manual.html next to ecdict.csv from the revision linked above. Run "python scripts/build_lookup.py INPUT_DIRECTORY assets/lookup" from the repository root. The table of contents may change over time.

The desktop and browser pinyin tables use kMandarin from the [Unicode 17.0 Unihan database](https://www.unicode.org/Public/17.0.0/ucd/Unihan.zip), © 1991–2026 Unicode, Inc. See [Unicode License v3](licenses/Unicode-3.0.txt). The generator takes the first reading for U+3400–U+9FFF where available, removes tone marks and represents ü as v. Run "python scripts/build_pinyin.py PATH_TO_Unihan.zip" to reproduce both tables.
