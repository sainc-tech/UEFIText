# Welcome to UEFIText!
This is a project i made when i get insanely bored in a way i uefi'd myselfed! its in one file bc why not ._. oops. look at history of uefitext for this! obv i loved to continue this insane project so i contiuned it in rust named "UEFIText-in-RUST" ofc im sa.inc im insane! ofc its ded by now but u can mess with it its *"powerful"* or *"simple"* never forget it if u see this

[![YouTube](https://img.shields.io/badge/YouTube-SA.inc-red?logo=youtube)](https://youtube.com/@sainccool123) ![Made in UEFI C](https://img.shields.io/badge/Made_in-UEFI_C-orange)
![Status](https://img.shields.io/badge/Status-Discontinued-red)

[UEFIText in gimp.](uefitext icon.png)

This is my project that i was working on it has useful apps and it looks like an os! it took me around 4 months (for new features and EVEN THE .ttf font!) for making this!!
[![YouTube](https://img.shields.io/badge/YouTube-SA.inc-red?logo=youtube)](https://youtube.com/@sainccool123) ![Made in UEFI C](https://img.shields.io/badge/Made_in-UEFI_C-green)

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


### And more! bc i dont want a full list ._.

U CAN LOOK AT THE CODE ALSO!!!!!! so theres no issue ;D

### EDK2 setup
U do need to set it up yourself ._. sry...
BUT u need to create the folder UEFITextPkg then git clone the repo but it uses the same layout so no setup is needed oh well....


## Build is
```bash
rm -rf ~/edk2/Build/UEFIText && cd ~/edk2 && source edksetup.sh # I do edk2 at home dir thats why it has the tilde ~ symbol!
build -p UEFITextPkg/UEFITextPkg.dsc -a X64 -t GCC -b DEBUG -c # or RELEASE if u want to.
```

ok now what? hmmmmmmmm.......
