# MiiWeather Beta 4

A Wii U weather app starring the active NNID Mii, using its saved face, hair,
clothing color, and gender to personalize the on-screen reporter and synthetic
Mii-style voice.

The voice is generated Mii-like babble rather than a recording or spoken text;
the active Mii's gender selects a lower male or higher female voice range.

Use the D-pad to browse saved locations, **A** to refresh, and **Y** to search
by a US ZIP code or Canadian postal code. In the search panel, use the D-pad to
select characters, **A** to add, **X** to delete, **Y** to search, and **B** to
cancel.

Press **X** on the main screen to choose among the Miis linked to NNID account
slots. A successful postal-code lookup is saved on the SD card separately for
the selected Mii. This uses account Miis supported by the Wii U SDK; it does not
enumerate every unlinked Mii Maker entry.

The app reports the Wii U's Wi-Fi connection separately from weather-service
availability, so a failed HTTPS request is not mistaken for a disconnected
console. HTTPS certificate checks remain enabled and use a bundled Mozilla
public CA trust store; if certificate validation still fails, check that the
Wii U's system date and time are correct.

The Beta 4 forecast board includes a seven-day Open-Meteo outlook, animated
loading and newsroom scenes, and synthesized 48 kHz Mii-style voice blips.
