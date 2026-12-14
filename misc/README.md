# Welcome to UEFIText! :D

### This is my UEFIText program 
It is built in obviously UEFI C and its built via EDK2 on LMDE! It has a taskbar, start menu, programs that u will use AND it took me around 1 week for making this!! ._. THAT IN ITSELF IS INSANE i used chatgpts WEAKEST model (or done in free plan) and i managed to build an os like EFI app! its cool if u want to see LOOK AT THE CODE DO CHANGE!

This is my project that i was working on it has useful apps and it looks like an os! it took me around 1 week for making this!! 
[![YouTube](https://img.shields.io/badge/YouTube-SA.inc-red?logo=youtube)](https://youtube.com/@sainccool123)

heres an app list:

## Apps List!

1. **Text Editor** (fun fact: this is THE original program for this before the os thing happened!)
2. **Calculator**
3. **Paint**
4. **Animation**
5. **A boring AI robot (somehow done!)**
6. **File Manager bc we need it!**
7. **classic snake**
8. **wreid notes ._.**
9. **Terminal**
10. **Disk looker**
11. **Task Manager**
12. **Mini IDE!**
13. *useless image viewer ._. literally..*
14. **File Archiver! :D** which doesnt work ._.
15. **os desktop**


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

MEOW! bye!
