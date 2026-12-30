# CYD Speed Monitor

## Motivation

Cars speed through our neighborhood regularly. We wanted to be able to collect data and maybe run some simple traffic calming experiments (i.e. see our slow down signs accomplish anything), and potentially make a case to the city for some changes.

To do that, we needed a device to collect vehicle speeds.

This repos contains the parts necessary for making your own traffic radar: what hardware to buy, code that makes them work together, and a case to hold it all together.


## Some Key Design Choices

- This project uses a radar, not a camera, to avoid collecting any individually identifiable information.
- The LD2451 was chosen because it has sufficient range (100 meters) and can penetrate windows so that it can be set up inside where it has easy access to outlets and doesn't need weather proofing.
- The device logs speeds to a csv file on an SD card. This allows long-running monitoring and easy access to the data, which can be opened in any spreadsheet editor.  
  - The device will run without an SD card so you can test speed monitoring, but no speed data will be retained
- A wifi connection is necessary to get sensible timestamps. This way we don't need an RTC module, which would increase cost by about 50% and also increase complexity non-trivially.
  - it will write speeds without a wifi connection, but it'll write milliseconds from boot as the timestamp.  

## Instructions


### Buy Hardware
There are two key pieces of hardware you need to buy:
- [Hi-link LD2451 radar](https://www.amazon.com/JMT-Vehicle-Monitoring-Measurement-Millimeter/dp/B0D9NJH9KR/)
  - you do need the test kit unless you already have a picoblade to individual pins cable
- [ESP32-2432S028R Cheap Yellow Display (CYD)](https://www.amazon.com/dp/B0FCXDVBVZ)

As of writing, those two parts cost $32.

You also need 
- an SD card
- a usb cable (should come with the CYD)

TODO: Find screws that match the enclosure and are widely available

###  Print the enclosure 

The enclosure stl for 3D printing the enclosure is in [/enclosure/enclosure.stl](./enclosure/enclosure.stl).
The original model was created with [OpenSCAD](https://openscad.org/) and the source is available in [enclosure.scad](./enclosure/enclosure.scad).

If you don't have a 3D printer, your public library may have one.

### Upload software to the device

This step still requires some comfort with programming tools.

Using CLI
1. clone this repository  
2. [install platformio cli](https://docs.piolabs.com/core/install/installer-script)
3. in your terminal cd to the cyd-speed-monitor repo
4. make sure the cyd microcontroller is plugged in to your computer
5. run `pio run --target upload --environment cyd2usb`

Using PlatformIO extension for VS Code
1. Clone this repository.
2. Make sure you have [VS Code installed](https://code.visualstudio.com/download)
3. Install the [PlatformIO extension for VS Code](https://marketplace.visualstudio.com/items?itemName=platformio.platformio-ide)
4. Open the cloned repo in VS Code
5. make sure the cyd microcontroller is plugged in to your computer
6. Run the upload task: 
   1. ctrl+Alt+U 
   2. or ctrl+shift+p then "PlatformIO: Upload"
   3. or in the platformio menu > Project tasks > cyd2usb > General > Upload


### Hardware connections

There's really only one hardware connection (other than the power cable). And that's the CYD to the radar.

The picoblade connector that came with the LD2451 test kit is the cable you need. 
The picoblade should be plugged into CN1 on the CYD. That's the white connector right next to the SD card slot.
  
CYD cables from left to right (assuming the CN1 and sd slot are facing away from you). Also assumes pins are on the far side from you on the LD2451 
- GND -> GND (second from the right)
- IO22 -> TX (fourth from right / third from right)
- IO27 -> RW (second from left)
- 3.3V -> VIN (first on the right)



### Configuration

#### Set up wifi

On your SD card, create a file at the root level called wifi.txt.
The first line is the SSID (name of the wifi network you'd see when choosing a network).
The second line is the wifi password, if there is one.

Insert your SD card into the CYD's SD card slot before plugging it in, or powercycle the board if it's already plugged in.


## Gotchas

- The CYD doesn't work with usb-c to usb-c cables. It's missing a needed resistor. You'll need usb-a to usb-c cable (which should come with the board), or you can use the micro usb port to power the board.
- If you remove the SD card, you need to power cycle the board for it to be recognized and write records agian.




