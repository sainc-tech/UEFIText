# Welcome to UEFIText!
This is a project i made when i get insanely bored in a way i uefi'd myselfed! its in one file bc why not ._. oops. look at history of uefitext for this! obv i loved to continue this insane project so i contiuned it in rust named "UEFIText-in-RUST" ofc im sa.inc im insane! ofc its ded by now but u can mess with it its *"powerful"* or *"simple"* tools. never forget it if u see this repo

[![YouTube](https://img.shields.io/badge/YouTube-SA.inc-red?logo=youtube)](https://youtube.com/@sainccool123) ![Made in UEFI C](https://img.shields.io/badge/Made_in-UEFI_C-orange)
![Status](https://img.shields.io/badge/Status-Discontinued-red)

![UEFIText in gimp.](misc/uefitext icon.png)

This is my project that i was working on it has useful apps and it looks like an os! it took me around 4 months (for new features and EVEN THE .ttf font!) for making this!!

## History of UEFIText
UEFIText existed as a TEXT EDITOR ONLY PROJECT WITH A GUI VIA UEFI's GOP services but when i saw file edit view bar on top it gave me an idea: *why not make a taskbar based environment in UEFI?* and a few builds later i did!
but the project felt A BIT boring so i added apps,settings,wallpapers,games AND dev tools too! All in one .c file ._. its messy but it works! and for the icon EVEN MADE A FONT!
A werid STORY: I was thinking about what program to make but i only knew 2 languages : Python and UEFI C. i was just bored looking at my computer for 1 hour thinking "what should i make?" then i looked at hobby oses i remember at a random project called GentleOS. i decidied to do a UEFI version of this called UEFIText. named as the original prototype WAS an liteal text editor ONLY in gop for experiment! but when the file edit view bar was on the top it emerged to be the taskbar and new apps like on the app list have been added. obv theres bugs and it was made on 7 models. SEVEN. bc of crappy ais on free tier thats why!

## Apps List!

1. **Text Editor** (fun fact: this is THE original program for this before the os thing happened!)
2. **Calculator**
3. **Paint**
4. **Animation**
5. **A boring AI robot (somehow done!)**
6. **File Manager bc we need it!**
7. **classic snake**
8. **Notes**
9. **Terminal**
10. **Disk looker**
11. **Task Manager**
12. **Mini IDE!**
13. **File Archiver! :D** which doesnt work ._.
14. **Sandbox**
15. **broken doom**
16. **cat**


## Build is
```bash
rm -rf ~/edk2/Build/UEFIText && cd ~/edk2 && source edksetup.sh # I do edk2 at home dir thats why it has the tilde ~ symbol!
build -p UEFITextPkg/UEFITextPkg.dsc -a X64 -t GCC -b DEBUG -c # or RELEASE if u want to.
```

# How to make a video?
I made a python script for this in the misc folder theres 1 format:
BAP and WAV for audio
Unlike a MP4 (8 MB) for a 20 min 480p video, Bap is just raw frames which gets rid of compression. Therefore, INFLATNG IT to 300MBS! So, I recommend using a around 20 min video for mono and 3 min for color. why???? look at the FAQ to find out!

### EDK2 setup
U do need to set it up yourself ._. sry...
BUT u need to create the folder UEFITextPkg then git clone the repo then source edksetup.sh then make -C BaseTools 'but it uses the same layout so no setup is needed oh well....'

# FAQ
### Why is .bap format huge than a single MP4 video?
Basically, no compression bc UEFI doesnt support compression so 1bit mono is around 20min and 16bit color is 3min. Mainly because 1bit is only black and white and 16bit color is 16 bits of color therefore inflating the size by around 2-3.5x the size. Thats why!

### WHY is limit higher than an normal OS?
Simple, its just UEFI doesnt manage memory unlike winslop (F**K U MICROSLOP) or linux and the firmware,GOP and other stuff in UEFI and UEFIText are used so finding unused memory is harder plus the video is loaded in RAM so i limited it to 1gb for stability!

### Why is it so slow when i move a window?
Moving it just redraws the window which makes it slow as crap and i tried my craping best to optimize it as shown by the frame test i did!

### why is the project archived?
well after i took a lot of time into this i did most of my changes privately and when i done all of the changes i need i push it via git! so thats why i archived it but u can mess with it!!!!!

ok now what? hmmmmmmmm.......
