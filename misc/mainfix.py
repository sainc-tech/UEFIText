#!/usr/bin/env python3
import shutil
import sys

def patch_main_c():
    filename = 'Main.c'

    # Create backup
    print(f"Backing up {filename} to {filename}.bak...")
    shutil.copy(filename, f"{filename}.bak")

    with open(filename, 'r', encoding='utf-8') as f:
        content = f.read()

    print("Injecting Mini Doom 3D and Maxwell Cat...")

    # 1. Add math.h include for cosf/sinf (needed for Doom rotation)
    if '#include <math.h>' not in content:
        content = content.replace('#include <Uefi.h>', '#include <Uefi.h>\n#include <math.h>')
        print("  [+] Added #include <math.h>")

    # 2. Inject Globals (after TetrisRandomState)
    doom_globals = '''
/* ============================================================
* MINI DOOM 3D (Raycasting)
* ============================================================ */
#define DOOM_MAP_W 16
#define DOOM_MAP_H 16
#define DOOM_WIN_W 320
#define DOOM_WIN_H 200

STATIC UINT8 gDoomMap[DOOM_MAP_H][DOOM_MAP_W] = {
  {1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1},
  {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
  {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
  {1,0,0,1,1,1,0,0,0,1,0,0,0,0,0,1},
  {1,0,0,1,0,1,0,0,0,1,0,0,0,0,0,1},
  {1,0,0,1,0,1,0,0,0,1,1,1,1,0,0,1},
  {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
  {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
  {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
  {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
  {1,0,0,1,1,1,1,1,0,1,1,1,1,0,0,1},
  {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
  {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
  {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
  {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
  {1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1}
};

STATIC float gDoomX = 3.5f, gDoomY = 3.5f;
STATIC float gDoomDirX = -1.0f, gDoomDirY = 0.0f;
STATIC float gDoomPlaneX = 0.0f, gDoomPlaneY = 0.66f;

/* ============================================================
* MAXWELL CAT DESKTOP PET
* ============================================================ */
STATIC INT32 gPetX = 200, gPetY = 200;
STATIC INT32 gPetVX = 2, gPetVY = 1;
STATIC UINTN gPetFrame = 0;
// 0=Transparent, 1=Orange, 2=Black(Eyes), 3=White(Belly)
STATIC UINT8 gPetSprite[2][16][16] = {
  { // Frame 0
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,1,1,1,1,1,1,1,1,0,0,0,0,0},
    {0,0,1,1,1,1,1,1,1,1,1,1,0,0,0,0},
    {0,0,1,1,2,2,1,1,2,2,1,1,0,0,0,0},
    {0,0,1,1,1,1,1,1,1,1,1,1,0,0,0,0},
    {0,0,0,1,1,1,1,1,1,1,1,0,0,0,0,0},
    {0,0,0,0,1,1,1,1,1,1,0,0,0,0,0,0},
    {0,0,0,0,1,1,1,1,1,1,0,0,0,0,0,0},
    {0,0,0,1,1,1,1,1,1,1,1,0,0,0,0,0},
    {0,0,1,1,1,1,1,1,1,1,1,1,0,0,0,0},
    {0,1,1,1,1,1,1,1,1,1,1,1,1,0,0,0},
    {0,1,1,1,1,1,1,1,1,1,1,1,1,0,0,0},
    {0,0,1,1,1,1,1,1,1,1,1,1,0,0,0,0},
    {0,0,0,1,1,1,1,1,1,1,1,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}
  },
  { // Frame 1 (Mirrored/Animated)
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,1,1,1,1,1,1,1,1,0,0,0},
    {0,0,0,0,1,1,1,1,1,1,1,1,1,1,0,0},
    {0,0,0,0,1,1,2,2,1,1,2,2,1,1,0,0},
    {0,0,0,0,1,1,1,1,1,1,1,1,1,1,0,0},
    {0,0,0,0,0,1,1,1,1,1,1,1,1,0,0,0},
    {0,0,0,0,0,0,1,1,1,1,1,1,0,0,0,0},
    {0,0,0,0,0,0,1,1,1,1,1,1,0,0,0,0},
    {0,0,0,0,0,1,1,1,1,1,1,1,1,0,0,0},
    {0,0,0,0,1,1,1,1,1,1,1,1,1,1,0,0},
    {0,0,0,1,1,1,1,1,1,1,1,1,1,1,1,0},
    {0,0,0,1,1,1,1,1,1,1,1,1,1,1,1,0},
    {0,0,0,0,1,1,1,1,1,1,1,1,1,1,0,0},
    {0,0,0,0,0,1,1,1,1,1,1,1,1,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}
  }
};
'''
    target = 'STATIC UINT32 gTetrisRandomState = 0x13579BDF;'
    if target in content:
        content = content.replace(target, target + doom_globals)
        print("  [+] Injected Doom & Cat Globals")
    else:
        print("  [!] ERROR: Could not find TetrisRandomState to inject globals!")
        return False

    # 3. Inject Doom Window Struct (before TetrisWin)
    doom_win = '''
STATIC UEFI_WINDOW gDoomWin = {
  150, 100, 336, 250, 150, 100, 336, 250,
  FALSE, FALSE, FALSE, FALSE, 0, 0, L"Mini Doom 3D", RenderDoom, InputDoom
};
'''
    target = 'STATIC UEFI_WINDOW gTetrisWin = {'
    if target in content:
        content = content.replace(target, doom_win + target)
        print("  [+] Injected gDoomWin struct")
    else:
        print("  [!] ERROR: Could not find gTetrisWin!")
        return False

    # 4. Inject Registry Entry (before Tetris)
    registry_entry = '{&gDoomWin, L"Doom3D", TRUE, FALSE},\n  '
    target = '{&gTetrisWin, L"Tetris", TRUE, FALSE},'
    if target in content:
        content = content.replace(target, registry_entry + target)
        print("  [+] Added Doom to App Registry")
    else:
        print("  [!] ERROR: Could not find Tetris registry entry!")
        return False

    # 5. Inject Function Declarations (before RenderTetris declaration)
    declarations = '''VOID RenderDoom(UEFI_WINDOW *Win);
BOOLEAN InputDoom(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
STATIC VOID UpdateMaxwellCat(VOID);
STATIC VOID RenderMaxwellCat(VOID);
'''
    target = 'VOID RenderTetris(UEFI_WINDOW *Win);'
    if target in content:
        content = content.replace(target, declarations + target)
        print("  [+] Injected function declarations")
    else:
        print("  [!] ERROR: Could not find RenderTetris declaration!")
        return False

    # 6. Inject Function Implementations (before RenderTetris implementation)
    implementations = r'''
VOID RenderDoom(UEFI_WINDOW *Win) {
  DrawWindowTitleBar(Win);
  INT32 CX = Win->X + 8, CY = Win->Y + 34;
  INT32 CW = Win->W - 16, CH = Win->H - 42;

  // Clear ceiling/floor directly to backbuffer for speed
  for (INT32 y = 0; y < CH; y++) {
    UINT32 color = (y < CH / 2) ? RGB(40, 40, 50) : RGB(20, 20, 30);
    UINT32 *row = &gBackBuffer[(CY + y) * gPixelsPerScanLine + CX];
    for (INT32 x = 0; x < CW; x++) row[x] = color;
  }

  // Raycasting
  for (INT32 x = 0; x < CW && x < DOOM_WIN_W; x++) {
    float cameraX = 2.0f * x / (float)DOOM_WIN_W - 1.0f;
    float rayDirX = gDoomDirX + gDoomPlaneX * cameraX;
    float rayDirY = gDoomDirY + gDoomPlaneY * cameraX;

    INT32 mapX = (INT32)gDoomX, mapY = (INT32)gDoomY;
    float sideDistX, sideDistY;
    float deltaDistX = (rayDirX == 0) ? 1e30f : fabsf(1.0f / rayDirX);
    float deltaDistY = (rayDirY == 0) ? 1e30f : fabsf(1.0f / rayDirY);
    INT32 stepX, stepY;
    INT32 hit = 0, side = 0;

    if (rayDirX < 0) { stepX = -1; sideDistX = (gDoomX - mapX) * deltaDistX; }
    else { stepX = 1; sideDistX = (mapX + 1.0f - gDoomX) * deltaDistX; }
    if (rayDirY < 0) { stepY = -1; sideDistY = (gDoomY - mapY) * deltaDistY; }
    else { stepY = 1; sideDistY = (mapY + 1.0f - gDoomY) * deltaDistY; }

    while (hit == 0) {
      if (sideDistX < sideDistY) { sideDistX += deltaDistX; mapX += stepX; side = 0; }
      else { sideDistY += deltaDistY; mapY += stepY; side = 1; }
      if (mapX < 0 || mapX >= DOOM_MAP_W || mapY < 0 || mapY >= DOOM_MAP_H) hit = 1;
      else if (gDoomMap[mapY][mapX] > 0) hit = 1;
    }

    float perpWallDist = (side == 0) ? (sideDistX - deltaDistX) : (sideDistY - deltaDistY);
    INT32 lineHeight = (INT32)(DOOM_WIN_H / perpWallDist);
    INT32 drawStart = -lineHeight / 2 + DOOM_WIN_H / 2;
    if (drawStart < 0) drawStart = 0;
    INT32 drawEnd = lineHeight / 2 + DOOM_WIN_H / 2;
    if (drawEnd >= DOOM_WIN_H) drawEnd = DOOM_WIN_H - 1;

    UINT32 color = (side == 1) ? RGB(150, 50, 50) : RGB(200, 70, 70);
    INT32 scale = CH / DOOM_WIN_H;
    if (scale < 1) scale = 1;

    for (INT32 y = drawStart; y < drawEnd; y++) {
      INT32 screenY = CY + (y * scale);
      if (screenY >= CY + CH) break;
      gBackBuffer[screenY * gPixelsPerScanLine + (CX + x)] = color;
    }
  }
  MarkDirtyRect(CX, CY, CX + CW, CY + CH);
  DrawString(L"WASD/Arrows to move | Mini Doom 3D", CX, CY + CH + 5, RGB(148, 163, 184));
}

BOOLEAN InputDoom(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last) {
  return TRUE; // Movement handled in PollKeyboard
}

STATIC VOID UpdateMaxwellCat(VOID) {
  gPetX += gPetVX;
  gPetY += gPetVY;
  // Bounce off screen edges (account for taskbar)
  if (gPetX <= 0 || gPetX >= (INT32)gScreenWidth - 64) gPetVX = -gPetVX;
  if (gPetY <= 0 || gPetY >= (INT32)gScreenHeight - 64 - TASKBAR_H) gPetVY = -gPetVY;
  // Animate every 10 frames
  if (gFrameCounter % 10 == 0) gPetFrame = (gPetFrame + 1) % 2;
}

STATIC VOID RenderMaxwellCat(VOID) {
  INT32 Scale = 4; // 16x16 -> 64x64 pixels
  for (INT32 y = 0; y < 16; y++) {
    for (INT32 x = 0; x < 16; x++) {
      UINT8 pixel = gPetSprite[gPetFrame][y][x];
      if (pixel == 0) continue; // Transparent
      UINT32 color = (pixel == 1) ? RGB(255, 136, 0) : ((pixel == 2) ? RGB(0, 0, 0) : RGB(255, 255, 255));
      DrawRect(gPetX + x * Scale, gPetY + y * Scale, Scale, Scale, color);
    }
  }
  MarkDirtyRect(gPetX, gPetY, gPetX + 64, gPetY + 64);
}
'''
    target = 'VOID RenderTetris(UEFI_WINDOW *Win) {'
    if target in content:
        content = content.replace(target, implementations + '\n' + target)
        print("  [+] Injected Doom & Cat functions")
    else:
        print("  [!] ERROR: Could not find RenderTetris implementation!")
        return False

    # 7. Inject Keyboard Handling (before Tetris handling in PollKeyboard)
    keyboard_block = r'''  if (gDoomWin.IsVisible && !gDoomWin.IsMinimized && IsTopWindow(&gDoomWin)) {
    float moveSpeed = 0.05f;
    float rotSpeed = 0.03f;
    if (Key.UnicodeChar == L'w' || Key.UnicodeChar == L'W' || Key.ScanCode == SCAN_UP) {
      if (gDoomMap[(INT32)gDoomY][(INT32)(gDoomX + gDoomDirX * moveSpeed * 20)] == 0) gDoomX += gDoomDirX * moveSpeed;
      if (gDoomMap[(INT32)(gDoomY + gDoomDirY * moveSpeed * 20)][(INT32)gDoomX] == 0) gDoomY += gDoomDirY * moveSpeed;
    }
    if (Key.UnicodeChar == L's' || Key.UnicodeChar == L'S' || Key.ScanCode == SCAN_DOWN) {
      if (gDoomMap[(INT32)gDoomY][(INT32)(gDoomX - gDoomDirX * moveSpeed * 20)] == 0) gDoomX -= gDoomDirX * moveSpeed;
      if (gDoomMap[(INT32)(gDoomY - gDoomDirY * moveSpeed * 20)][(INT32)gDoomX] == 0) gDoomY -= gDoomDirY * moveSpeed;
    }
    if (Key.ScanCode == SCAN_LEFT) {
      float oldDirX = gDoomDirX; gDoomDirX = gDoomDirX * cosf(rotSpeed) - gDoomDirY * sinf(rotSpeed); gDoomDirY = oldDirX * sinf(rotSpeed) + gDoomDirY * cosf(rotSpeed);
      float oldPlaneX = gDoomPlaneX; gDoomPlaneX = gDoomPlaneX * cosf(rotSpeed) - gDoomPlaneY * sinf(rotSpeed); gDoomPlaneY = oldPlaneX * sinf(rotSpeed) + gDoomPlaneY * cosf(rotSpeed);
    }
    if (Key.ScanCode == SCAN_RIGHT) {
      float oldDirX = gDoomDirX; gDoomDirX = gDoomDirX * cosf(-rotSpeed) - gDoomDirY * sinf(-rotSpeed); gDoomDirY = oldDirX * sinf(-rotSpeed) + gDoomDirY * cosf(-rotSpeed);
      float oldPlaneX = gDoomPlaneX; gDoomPlaneX = gDoomPlaneX * cosf(-rotSpeed) - gDoomPlaneY * sinf(-rotSpeed); gDoomPlaneY = oldPlaneX * sinf(-rotSpeed) + gDoomPlaneY * cosf(-rotSpeed);
    }
    return;
  }
'''
    target = '  if (gTetrisWin.IsVisible && !gTetrisWin.IsMinimized && IsTopWindow(&gTetrisWin)) {'
    if target in content:
        content = content.replace(target, keyboard_block + target)
        print("  [+] Injected Doom keyboard controls")
    else:
        print("  [!] ERROR: Could not find Tetris keyboard block!")
        return False

    # 8. Inject Main Loop Calls (before SwapBuffers in UefiMain)
    main_loop_calls = '''    // Update and render Maxwell Cat over everything
    UpdateMaxwellCat();
    RenderMaxwellCat();
'''
    target = '    SwapBuffers();'
    if target in content:
        content = content.replace(target, main_loop_calls + target)
        print("  [+] Injected Cat update/render calls in main loop")
    else:
        print("  [!] ERROR: Could not find SwapBuffers() in UefiMain!")
        return False

    # Write patched file
    with open(filename, 'w', encoding='utf-8') as f:
        f.write(content)

    print("\n✅ SUCCESS! All features injected.")
    print("   ➤ Open 'Mini Doom 3D' from the Start menu.")
    print("   ➤ Use WASD/Arrows to move and look around.")
    print("   ➤ Watch Maxwell Cat bounce around your desktop!")
    print("   ➤ Don't forget to rebuild: build -a X64 -t GCC5 -p UEFITextPkg.dsc")
    return True

if __name__ == '__main__':
    try:
        patch_main_c()
    except Exception as e:
        print(f"\n❌ ERROR: {e}")
        print("Restoring backup...")
        shutil.copy('Main.c.bak', 'Main.c')
        sys.exit(1)
