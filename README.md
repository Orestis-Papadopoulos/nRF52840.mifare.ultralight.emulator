# Goal
Emulate a Mifare Ultralight EV1 128 bytes with hardware cheaper than the [Chameleon Ultra](https://lab401.com/products/chameleon-ultra?srsltid=AY6E963KSUuMHXx0YGtUZVWbHT55pZN8SUc4wrYxBWNArg4NwQll-jL3).

# Hardware Tools
1. Development board: Seeed XIAO nRF52840 (implemented by the Chameleon Ultra); purchased from [here](https://nettop.gr/index.php/development-boards/grove/seeed-studio-xiao-nrf52840.html)
2. Rechargeable battery: Li-po 3.7V 550mAh; purchased from [here](https://www.nettop.gr/index.php/eksartimata/battery/rechargeable-batteries/battery-li-po-3-7v-550mah.html)
3. Antenna: 13.56MHz NFC

# Instructions
1. Setup Arduino IDE for the board by following the instructions [here](https://wiki.seeedstudio.com/XIAO_BLE/#getting-started)
2. Make sure the battery is charged (use voltmeter); if it is not, plug in a phone charger on the board while the battery is connected; an LED should be lit if the battery is charging; once fully charged, the LED should turn off
3. Configure the tag data in the config.h file
4. Install the .ino script on the board
