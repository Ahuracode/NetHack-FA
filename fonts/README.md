# Fonts shipped with NetHack-FA

Vazirmatn v33.003 (Regular, Medium, Bold) by Saber Rastikerdar and the
Vazirmatn Project Authors, from the official release
<https://github.com/rastikerdar/vazirmatn/releases/tag/v33.003>
(`vazirmatn-v33.003.zip`, files `fonts/ttf/Vazirmatn-{Regular,Medium,Bold}.ttf`).
Licensed under the SIL Open Font License 1.1, see `OFL.txt`.

SHA-256:

    b69fd4c680b8f3f225feabcc655a2c585d97627b8f5f5c0f9985e894069f3a56  Vazirmatn-Regular.ttf
    b986623e4ddef10755e04be39f8ea7bcb1dc08bfe8dd0aa6af395736f256ad4a  Vazirmatn-Medium.ttf
    f635fdbea28f265de395ba83b4b1570dcf2f58d13c65469e61903b1c2d2ae723  Vazirmatn-Bold.ttf

The Windows GUI (`NetHackW.exe`, built with `NH_L10N=1`) loads these files
privately at startup from the `fonts` folder next to the executable (or in
the data directory): DirectWrite gets them through an in-memory font set,
GDI through `AddFontResourceExW(..., FR_PRIVATE)`.  They are never
installed system-wide.  Missing glyphs fall back to Segoe UI / Tahoma.
