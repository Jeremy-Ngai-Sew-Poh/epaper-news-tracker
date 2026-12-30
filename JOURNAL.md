---
title: "ePaper News Tracker"
author: "Jeremy-Ngai-Sew-Poh"
description: "all in one display for latest news, stock market and weather"
created_at: "2026-12-07"
---

# December 9: Completed UI sketch for the e paper in canva

Today i worked on the ui layout of the screen in canva. personally spent alot of time debating over fonts lol. but it turned out alright. i love the air quality threshold and the stock market colours. best thing is that its a 6 colour e paper, so with dithering anyhting is possible yay.

![journal](images/journal/journal1.1.png)

**Total time spent: 1.5 hours**

# December 11: Converted canva sketch into code

After the sketch is done, i now need to convert the sketch into display code. it took me a few hours to get everything right cuz i had to adjust every elements pixel by pixel bruh. but anyways with grids, it makes it a little easier. later i will work on the cloudflare worker code and api.

![journal](images/journal/journal2.1.png)
![journal](images/journal/journal2.2.jpg)

**Total time spent: 5 hours**

# December 16: Designed enclosure CAD assembly in fusion

Spent the last few days designing the enclosure for the epaper. decided to 3d print the frame and use custom cut acrylic board for the epaper backplate and cover since it is much cheaper. the case turned out really neat and uniform. and i spent majority of the time figuring out space for screws. im excited to see how it turns out after assembling it irl!

![journal](images/journal/journal3.1.png)
![journal](images/journal/journal3.2.png)
![journal](images/journal/journal3.3.png)

**Total time spent: 6 hours**

# December 19: Coded line graph function for currency changes 

I worked on the code to plot and draw graph for the currency history for the past 5 days. i had to do alot of trial and error cuz its kinda complex and ive never done it before. took some reference from online.

![journal](images/journal/journal4.1.png)
![journal](images/journal/journal4.2.png)

**Total time spent: 3 hours**

# December 21: Write code for connecting wifi and fetching data from worker

Worked on the code to connect the esp32 to wifi and fetch all the display data and mapped the variables from my cloudflare worker which combines all api fetching into a single json. just ordered the case and acrylic board yay.

![journal](images/journal/journal5.1.png)
![journal](images/journal/journal5.2.png)

**Total time spent: 1.5 hours**

# December 24: Write code for syncing time from ntp to schedule next update time

i just noticed i cant set a fixed timer for the esp32 to wake up cuz each time esp32 wakes it takes roughly 50 second to fetch everything and update the screen. if like this the update time will just drift from time to time, so we needa calculate the time difference to set the timer for when it wakes up.

![journal](images/journal/journal6.1.png)
![journal](images/journal/journal6.2.png)

**Total time spent: 1.5 hours**

# December 26: Write code to connect wifi via wifimanager captive portal and set a double reset detection to trigger setup mode

i installed the wifimanager library so changing wifi can be seamless and easy to do so. but opening the setup portal everytime it fails to connect to the wifi waste battery when there is no one to set it up. so i made the double press detection for the reset button to trigger setup mode to connect new wifi. it was tough cuz its my first time using this library.

![journal](images/journal/journal7.1.png)
![journal](images/journal/journal7.2.png)

**Total time spent: 3 hours**

# December 27: Designed structural ribs in fusion to prevent bowing

now i have the nylon printed frame and the acrylic backplate already, but the huge problem is that the entire frame can be bowed and flexed easily, which if i installed the fragile epaper, it would crack instantly. what a morning surprize, got me a headache cuz budget was tight. but nevertheless, i designed a big rib around the perimeter and middle to stop it.

![journal](images/journal/journal8.1.png)
![journal](images/journal/journal8.2.png)

**Total time spent: 1 hours**

# December 30: Add battery cut off on threshold to protect battery 

i almost forgot about this safety feature lol, to protec the battery. so i wrote the code to draw the battery pill red when its under 3.7v, and show a battery charging message at 3.4v and finally stop working at 3.3v so the battery is at most protected and wont burn my house down.

![journal](images/journal/journal9.1.png)
![journal](images/journal/journal9.2.png)

**Total time spent: 1.5 hours**

# December 30: Wrote readme and finalise github files

everything is DONE it looks so fire with the bezel. wrote some stuff on readme and exported files for github.

![journal](images/journal/journal10.1.png)

**Total time spent: 1 hours**