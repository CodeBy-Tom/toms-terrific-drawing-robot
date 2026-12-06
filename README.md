# Tom's Terrific Drawing Robot

This is a robot that draws with a real pen on A5 paper. I pick an SVG file on my PC, send it to the robot over Bluetooth, and it draws it.

![The robot drawing my logo](images/photo-robot.jpg)

## How it works

The paper lies on a plate that moves forward and back. The pen sits on a head above it and moves left and right. A small servo lifts the pen up and puts it down. Two stepper motors with belts do move the head and plate, and two limit switches tell the robot where the edge is.

There is also a touch screen. It shows what the robot is doing and has the PRINT button.

## How to use it

1. Turn the robot on.
2. Open ***DesktopApp/DrawingRobotHost.exe*** on a Windows PC with Bluetooth.
3. Click Connect. The robot asks if you allow it, tap ALLOW.
4. Click Open SVG and pick a drawing.
5. Use the two sliders to set how detailed and how big it is.
6. Click Send to Plotter and wait until the bar on the robot is full.
7. Put a sheet of A5 paper on the plate and a pen in the holder.
8. Tap PRINT on the robot.

If something goes wrong, tap CANCEL on the robot.

In the settings you can also move the motors by hand, lift and lower the pen, and draw some test patterns.

## Why I made it

I wanted to build a plotter for a long time. My last robotics project ended spectacularly when one of the motors caught fire, and I never got my motivation back after that and kept to non moving circuts. This hackathon convinced me to get give it another shot. I even got a fire extinguisher this time.

## 3D model

I made all the parts in OpenSCAD and printed them. Every part is a STEP file in the ***step*** folder.

![The whole robot](images/x-axis.png)

![Model in OpenSCAD](images/FrameDay4.png)

![The plate that moves the paper](images/y-axis.png)

![The pen lift](images/pen-lift.png)

## PCB

I made the PCB in KiCad. The files are in the ***Drawing Robot(Kicad Files)*** folder. It has the ESP32, the two motor drivers, and plugs for the screen, the servo and the limit switches.

![PCB from the top](images/pcb-render-top.png)

![PCB from the bottom](images/pcb-render-bottom.png)

## Schematic

![Schematic](images/schematic.png)

## Wiring

Right now the robot runs on an ESP32 dev board on a breadboard, with these pins. The PCB uses other pins, those are in the schematic.

| What | Pin |
|---|---|
| X motor step / dir | 19 / 21 |
| Y motor step / dir | 16 / 17 |
| Enable for both drivers | 18 |
| X limit switch | 22 |
| Y limit switch | 23 |
| Pen servo | 5 |
| Screen CS / DC / RST | 32 / 14 / 13 |
| Screen MOSI / MISO / SCK | 26 / 27 / 25 |
| Touch CS / IRQ | 33 / 34 |
| Backlight | 4 |

## The code

***Displaycode*** is the code for the robot. Open it in the Arduino IDE, install all needed libraries, pick "ESP32 Dev Module" and upload it.

***DesktopApp*** is the Windows app. The exe is already in the folder. If you want to build it yourself, run ***build.bat***.

## Demo video

Click the picture to watch it on YouTube:

[![Demo video on YouTube](https://img.youtube.com/vi/0SyRN2DghCc/maxresdefault.jpg)](https://youtu.be/0SyRN2DghCc)

## Photos

The pen lift while it is drawing:

![Pen lift](images/photo-pen-lift.jpg)

One of the motors with its belt:

![Motor and belt](images/photo-motor-belt.jpg)

The two limit switches:

![Limit switch at the pen bridge](images/photo-limit-switch-pen.jpg)

![Limit switch at the plate](images/photo-limit-switch-plate.jpg)
