# Kuruma de DS and translations

This fork adds two things to melonDS: the Bluetooth car navigation link that
クルマでDS (Kuruma de DS, UZCJ) needs, and translation patches applied as a game loads.

## Kuruma de DS

The game was sold to go with certain car navigation units. Its cartridge has a Bluetooth
chip, and the car tells the game where it is, sends it maps, and plays its voices through
the car's speakers. melonDS now emulates the chip and stands in for the car.

You need your own dump of the game. Open it as any other. To play an outing:

1. In the game, register the car navi (Settings > Navi Setup in the English patch). It
   finds melonDS's one without doing anything else.
2. Open **System > Car navigation (GPS)...**, pick a place from the list, type coordinates,
   or click on the map.
3. Start an outing by car. Raise the speed in the window to drive, and turn the dial to
   steer.

The window can stay open while you play. The place is remembered, the speed isn't, so you
always start parked. Turning the unit's power off is what the game sees when a car is
switched off.

The game only knows Japan, so places outside it are not accepted.

### What to expect

* Maps come from the Geospatial Information Authority of Japan (GSI) over the internet the
  first time you visit a place, and from the cache folder after that. Without a connection
  the game runs, with blank maps.
* The game names the town you are in. It is worked out from the nearest town centre, so it
  can be off by one close to a boundary.
* The voices are heard. Some music and sound effects were stored in the car's unit and not
  in the game; those are silent, since nobody has dumped one.
* Savestates work, including while connected.

## Translations

**File > Translations > Install translation...** copies a patch into the `translations`
folder next to melonDS's configuration. From then on it is applied in memory each time the
game is opened. The ROM file is never changed, and the save file is shared with the
untranslated game. Untick *Use translations* to play the original.

BPS, IPS and xdelta patches work. A BPS patch says which ROM it is for. The others don't, so
their file name has to start with the game code and a dash (`UZCJ-english.xdelta`);
installing one with the game open names it that way.

### The English translation

`translations/kuruma-en.bps` is an English patch for the Japanese version of the game. The
Windows download has it installed already, and so do portable Windows builds made from this
source. Anywhere else, install it from the menu above. The game is not included; you need
your own dump.

It covers the menus, messages, the hosts' conversation and place names. The quizzes, the
sightseeing guides, song lyrics, staff credits, the title logo and some picture labels are
still in Japanese. The voices are the original ones. Its letters are drawn from Liberation
Sans Narrow.

## Tests

Configure with `-DBUILD_KURUMA_TESTS=ON` and run `kuruma-tests`. No ROM is needed.
`kuruma-tests patch ROM PATCH OUT` applies a patch to a file.

## Credits

* windwakr, whose DeSmuME patch first got this game past its cartridge check and showed
  which flash commands it uses
* Davey-Hughes, whose Typing Adventure keyboard work in melonDS PR #2755 this is built on
* kynex7510 (PTSM) and shonumi, for their notes on the Bluetooth cartridge
* Map tiles: [Geospatial Information Authority of Japan](https://maps.gsi.go.jp/development/ichiran.html)
