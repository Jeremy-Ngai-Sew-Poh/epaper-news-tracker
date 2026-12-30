# ePaper News Tracker

Latest news, stock market, weather at a glance on a big epaper display.

it only does a single HTTPS request with auth token and device status headers, renders the display, and returns to deep sleep to save battery. The Cloudflare Worker does parallel API fetching, structure news format from BBC World and CNA World on the cloud. 

![Img](images/hero_image.jpg)
![Img](images/back_view.jpg)

Demo video: https://vimeo.com/1258716909

It really feels like a newspaper and feel somewhat interesting and really nice to hang it on the wall, so I built it

## Repository Structure
* `cad/`: Fusion assembly, 3D print file, and `.dxf` cutting file.
* `firmware/`: Arduino IDE code for ESP32.
* `javascript/`: Cloudflare worker code.
* `images/`: Project images and journal

## Bill of Material
| Component | Variation | Quantity | Price |
| :--- | :--- | :---: | :---: |
| [13.3" spectra™ 6 E-Ink ePaper Display](https://www.seeedstudio.com/13-3inch-Six-Color-eInk-ePaper-Display-with-1200x1600-Pixels-p-6569.html?sensecap_affiliate=ubcJlOC&referring_service=link) | - | 1 | $149.00 |
| [XIAO ePaper Display Board(ESP32-S3) - EE02](https://www.seeedstudio.com/XIAO-ePaper-Display-Board-ESP32-S3-EE02-p-6639.html?sensecap_affiliate=ubcJlOC&referring_service=link) | EE02 | 1 | $14.90 |
| [606090 LiPo Battery](https://s.click.aliexpress.com/e/_c35iJfhT) | - | 1 | $8.00 |
| JLC3DP 3D SLS Nylon print: Frame | - | 1 | $25.00 |
| PLA 3D Printed structural ribs | - | 1 | $4.00 |
| Custom cut acrylic board: Backplate | 3mm thick | 1 | $3.00 |
| Custom cut acrylic board: Cover | 2mm thick | 1 | $3.00 |
| [M2.5 flat screws](https://s.click.aliexpress.com/e/_c2RKWRcG) | 6mm length | 4 | $1.00 |
| [M3 flat screws](https://s.click.aliexpress.com/e/_c2RKWRcG) | 12mm length | 8 | $1.00 |
| [M3 flat screws](https://s.click.aliexpress.com/e/_c2RKWRcG) | 10mm length | 10 | $1.00 |
| **Total** | | | **$209.90** |

## Design

### How it Works
1. When ESP32 wakes up: Battery check -> Double reset detection -> Wi-Fi -> NTP -> GET/ with auth token and status headers
2. Cloudflare worker: Verify auth -> Parse headers -> Parallel fetch: IQAir, Yahoo Finance, BBC & CNA RSS, Gemini 3.5 Flash Lite -> Length fix retry
3. Returns 200 OK ESP32: Render JSON variable on epaper -> NVS & RTC memory -> Deep sleep

### Hardware Specification
| Part | Specification |
| :--- | :--- |
| Display Panel | 13.3-inch Spectra 6 e-paper |
| MCU & Driver | Seeed Studio XIAO ePaper EE02 (ESP32-PLUS) |
| Power | 1S 606090 Li-Po pouch battery |
| Front Frame | 3201PA-F SLS Nylon 3D-printed frame | 
| Rear Enclosure | Custom laser cut 3 mm acrylic backplate and 2 mm rear cover with wall mount keyhole |
| Stiffening | Split 4.5 mm 3D-printed structural ribs |
| Panel Mounting | Acrylic tape |
| Enclosure Mounting | M2.5 and M3 from various length |
| Wall Mounting | Keyhole on back cover for M4 screws |
| Refresh Schedule | 07:00 and 12:00 MYT, sycned via NTP |
| Hardware Cost | RM845.02 ($202.52) |

## CAD Design & Layout
play with the assembly here, its neat: https://a360.co/4kBIEJh

![CAD](images/CAD_front.png)
![CAD](images/CAD_back.png)

Designed in Autodesk Fusion.
