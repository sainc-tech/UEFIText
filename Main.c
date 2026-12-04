#include <Uefi.h>
#include <Library/UefiLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>
#include <Protocol/GraphicsOutput.h>
#include <Protocol/SimplePointer.h>
#include <Protocol/AbsolutePointer.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleFileSystem.h>
#include <Protocol/BlockIo.h>
#include <Protocol/PciIo.h>
#include <Library/PrintLib.h>
#include <Guid/FileInfo.h>
#include <emmintrin.h>
#include "matrix_art.h"

#if defined(_MSC_VER)
#include <intrin.h>
#define io_outb(port, val) __outbyte((unsigned short)(port), (unsigned char)(val))
#define io_inb(port)       __inbyte((unsigned short)(port))
#else
STATIC inline VOID io_outb(UINT16 port, UINT8 val) {
  __asm__ __volatile__("outb %0, %1" : : "a"(val), "Nd"(port));
}
STATIC inline UINT8 io_inb(UINT16 port) {
  UINT8 ret;
  __asm__ __volatile__("inb %1, %0" : "=a"(ret) : "Nd"(port));
  return ret;
}
#endif

#if defined(_MSC_VER)
#define read_tsc() __rdtsc()
#else
STATIC inline UINT64 read_tsc(VOID) {
  UINT32 lo, hi;
  __asm__ __volatile__("rdtsc" : "=a"(lo), "=d"(hi));
  return ((UINT64)hi << 32) | (UINT64)lo;
}
#endif

#ifndef EFI_ABSPTR_TOUCH_OR_FIRST_BUTTON
#define EFI_ABSPTR_TOUCH_OR_FIRST_BUTTON 0x00000001
#endif
#ifndef EFI_ABSP_TouchActive
#define EFI_ABSP_TouchActive 0x00000001
#endif

#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#endif

#define RGB(r,g,b)          ((UINT32)(((r)<<16)|((g)<<8)|(b)))

/* ============================================================
 * RUNTIME-THEMABLE COLORS
 * ============================================================ */
STATIC UINT32 gThemeDesktop     = RGB(30, 41, 59);
STATIC UINT32 gThemeTopbarBg    = RGB(15, 23, 42);
STATIC UINT32 gThemeWinBg       = RGB(51, 65, 85);
STATIC UINT32 gThemeWinBorder   = RGB(100, 116, 139);
STATIC UINT32 gThemeCanvas      = RGB(15, 15, 15);
STATIC UINT32 gThemeTitleActive = RGB(37, 99, 235);
STATIC UINT32 gThemeBtnClose    = RGB(225, 29, 72);
STATIC UINT32 gThemeText        = RGB(241, 245, 249);
STATIC UINT32 gThemeCursor      = RGB(59, 130, 246);
STATIC UINT32 gThemeToolbarBg   = RGB(30, 58, 138);
STATIC UINT32 gThemeMenuBg      = RGB(30, 41, 59);
STATIC UINT32 gThemeMinimapBg   = RGB(20, 25, 35);

#define COLOR_DESKTOP      gThemeDesktop
#define COLOR_TOPBAR_BG    gThemeTopbarBg
#define COLOR_WIN_BG       gThemeWinBg
#define COLOR_WIN_BORDER   gThemeWinBorder
#define COLOR_CANVAS       gThemeCanvas
#define COLOR_TITLE_ACTIVE gThemeTitleActive
#define COLOR_BTN_CLOSE    gThemeBtnClose
#define COLOR_TEXT         gThemeText
#define COLOR_CURSOR       gThemeCursor
#define COLOR_TOOLBAR_BG   gThemeToolbarBg
#define COLOR_MENU_BG      gThemeMenuBg
#define COLOR_MINIMAP_BG   gThemeMinimapBg

STATIC UINT32  gFrameDelayUs = 0;
STATIC UINT64 gTscPerUs = 0;
STATIC UINT32 gFps = 0;
STATIC UINT32 gFrameCounter = 0;
STATIC UINT64 gFpsWindowStart = 0;
STATIC BOOLEAN gSoundEnabled = TRUE;

typedef enum {
  AudioControllerNone = 0,
  AudioControllerHda,
  AudioControllerAc97
} AUDIO_CONTROLLER_KIND;

/* The first supported controller selected at boot stays selected this session. */
STATIC AUDIO_CONTROLLER_KIND gAudioControllerKind = AudioControllerNone;
STATIC EFI_PCI_IO_PROTOCOL *gAudioPciIo = NULL;
STATIC EFI_HANDLE gAudioControllerHandle = NULL;
STATIC UINT16 gAudioControllerVendorId = 0;
STATIC UINT16 gAudioControllerDeviceId = 0;
STATIC EFI_STATUS gHdaInitStatus = EFI_NOT_READY;
STATIC UINT16 gHdaCodecPresenceMask = 0;
STATIC UINT16 gHdaGlobalCapabilities = 0;
STATIC EFI_STATUS gHdaCodecQueryStatus = EFI_NOT_READY;
STATIC UINT8 gHdaCodecAddress = 0xFF;
STATIC UINT32 gHdaCodecId = 0;
STATIC UINT32 gHdaCodecRevision = 0;
STATIC EFI_STATUS gHdaSpeakerScanStatus = EFI_NOT_READY;
STATIC UINT8 gHdaAudioFunctionGroupNid = 0xFF;
STATIC UINT8 gHdaSpeakerPinNid = 0xFF;
STATIC UINT32 gHdaSpeakerPinConfig = 0;
STATIC UINT32 gHdaSpeakerPinCaps = 0;
STATIC UINT8 gHdaSpeakerPinConnectionCount = 0;
STATIC EFI_STATUS gHdaSpeakerConnectionStatus = EFI_NOT_READY;
STATIC UINT16 gHdaSpeakerConnectionNid = 0xFFFF;
STATIC UINT16 gHdaSpeakerConnectionRaw = 0;
STATIC BOOLEAN gHdaSpeakerConnectionLongForm = FALSE;
STATIC BOOLEAN gHdaSpeakerConnectionIsRange = FALSE;
STATIC EFI_STATUS gHdaSpeakerConnectedWidgetStatus = EFI_NOT_READY;
STATIC UINT32 gHdaSpeakerConnectedWidgetCaps = 0;
STATIC UINT8 gHdaSpeakerConnectedWidgetType = 0xFF;
STATIC EFI_STATUS gHdaPcmTestStatus = EFI_NOT_READY;
STATIC EFI_STATUS gHdaLastToneStatus = EFI_NOT_READY;
STATIC UINT32 gHdaLastToneFrequency = 0;
STATIC UINT32 gHdaLastToneDuration = 0;
STATIC BOOLEAN gHdaLastToneUsedPcm = FALSE;
STATIC BOOLEAN gHdaLastToneUsedPit = FALSE;
STATIC UINT32 gHdaPcmTestPosition = 0;
STATIC UINT32 gHdaPcmTestStreamOffset = 0;


#define MAX_WINDOWS 64
STATIC UINTN gWindowCount = 0;

#define MAX_POINTER_DEVICES 8
#define MAX_TEXT            4096
#define MAX_FILES           32
#define PAINT_W             250
#define PAINT_H             180
#define ANIM_W              100
#define ANIM_H              70
#define MAX_ANIM_FRAMES     8
#define TERM_LINES          14
#define TERM_COLS           50

#define TASKBAR_H            32
#define TASKBAR_START_W      62
#define TASKBAR_SCROLL_W     24
#define TASKBAR_BUTTON_W     62
#define TASKBAR_BUTTON_H     24
#define TASKBAR_CLOCK_W      120
#define TASKBAR_POWER_W      64
#define TASKBAR_GAP          4

#define SNAKE_GRID_W        20
#define SNAKE_GRID_H        15
#define SNAKE_CELL_SZ       12
#define SNAKE_MAX_LEN       (SNAKE_GRID_W * SNAKE_GRID_H)

#define STORE_APP_COUNT 5
#define BROWSER_URL_MAX 128
#define OFFICE_DOC_MAX 4096
#define OFFICE_SHEET_MAX 2048
#define OFFICE_SLIDE_MAX 2048

typedef enum {
  TOOL_PENCIL, TOOL_BRUSH, TOOL_SQUARE, TOOL_CIRCLE,
  TOOL_TRIANGLE, TOOL_TEXT, TOOL_PAN, TOOL_MOVE
} PAINT_TOOL;

typedef struct UEFI_WINDOW UEFI_WINDOW;
typedef VOID (*WIN_RENDER_FUNC)(UEFI_WINDOW *Win);
typedef BOOLEAN (*WIN_INPUT_FUNC)(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN LeftClick, BOOLEAN LastClick);

struct UEFI_WINDOW {
  INT32 X, Y, W, H;
  INT32 OldX, OldY, OldW, OldH;
  BOOLEAN IsMaximized;
  BOOLEAN IsMinimized;
  BOOLEAN IsVisible;
  BOOLEAN IsDragging;
  INT32 DragOffsetX;
  INT32 DragOffsetY;
  CHAR16 Title[64];
  WIN_RENDER_FUNC Render;
  WIN_INPUT_FUNC Input;
};

typedef enum { EDITOR_MENU_NONE, EDITOR_MENU_FILE, EDITOR_MENU_EDIT, EDITOR_MENU_VIEW } EDITOR_MENU_STATE;

STATIC EFI_GRAPHICS_OUTPUT_PROTOCOL *gGop = NULL;
STATIC UINT32 *gFrameBuffer = NULL;
STATIC UINT32 *gBackBuffer = NULL;
STATIC UINT32 gScreenWidth = 1024, gScreenHeight = 768, gPixelsPerScanLine = 1024;

STATIC EFI_SIMPLE_POINTER_PROTOCOL *gMouseDevices[MAX_POINTER_DEVICES];
STATIC UINTN gNumMouseDevices = 0;
STATIC EFI_ABSOLUTE_POINTER_PROTOCOL *gAbsMouse = NULL;
STATIC INT32 gMouseX = 400, gMouseY = 300;

STATIC BOOLEAN gStartMenuOpen = FALSE;
STATIC BOOLEAN gShowPowerDialog = FALSE;
STATIC BOOLEAN gInShellMode = FALSE;

STATIC CHAR16 gShellCmdBuf[128] = L"";
STATIC UINTN gShellCmdLen = 0;
STATIC CHAR16 gShellLog[20][80];
STATIC UINTN gShellLogCount = 0;

STATIC BOOLEAN gInTextTermEditor = FALSE;
STATIC CHAR16 gTextTermFileName[64] = L"untitled";
STATIC CHAR16 gTextTermBuffer[MAX_TEXT] = L"";
STATIC UINTN gTextTermLen = 0;
STATIC CHAR16 gTextTermStatus[64] = L"Editing file...";

STATIC CHAR16 gCalcDisplay[32] = L"0";
STATIC INT32 gCalcVal1 = 0;
STATIC CHAR16 gCalcOp = L'\0';
STATIC BOOLEAN gCalcNewEntry = TRUE;

typedef struct { INT32 X, Y; } POINT;
STATIC POINT gSnakeBody[SNAKE_MAX_LEN];
STATIC UINTN gSnakeLength = 3;
STATIC INT32 gSnakeDirX = 1, gSnakeDirY = 0;
STATIC POINT gSnakeFood = {10, 7};
STATIC BOOLEAN gSnakeGameOver = FALSE;
STATIC UINT32 gSnakeScore = 0;
STATIC UINTN gSnakeTick = 0;

STATIC CHAR16 gTextBuffer[MAX_TEXT];
STATIC UINTN gTextLen = 0;
STATIC CHAR16 gTextFileName[64] = L"untitled.txt";
STATIC BOOLEAN gWordWrap = TRUE, gShowMinimap = FALSE;
STATIC EDITOR_MENU_STATE gEditorMenuState = EDITOR_MENU_NONE;

STATIC CHAR16 gFindBuf[32] = L"", gReplaceBuf[32] = L"";
STATIC UINTN gFindLen = 0, gReplaceLen = 0;
STATIC INT32 gActiveField = 0;

STATIC UINT32 gPaintCanvas[PAINT_W * PAINT_H];
STATIC UINT32 gCurrentColor = RGB(255, 255, 255);
STATIC PAINT_TOOL gCurrentTool = TOOL_BRUSH;
STATIC INT32 gPanOffsetX = 0, gPanOffsetY = 0;
STATIC INT32 gPanLastX = 0, gPanLastY = 0;
STATIC CHAR16 gPaintTextBuf[32] = L"";
STATIC UINTN gPaintTextLen = 0;
STATIC INT32 gPaintTextTargetX = -1, gPaintTextTargetY = -1;
STATIC BOOLEAN gPaintTypingText = FALSE;
#define SANDBOX_GRID_W 180
#define SANDBOX_GRID_H 100
#define SANDBOX_CELL_SIZE 3

typedef enum {
  SB_EMPTY = 0,
  SB_SAND,
  SB_WATER,
  SB_WALL,
  SB_MUD,
  SB_STONE,
  SB_FIRE,
  SB_STEAM,
  SB_SMOKE,
  SB_OIL,
  SB_LAVA,
  SB_ACID,
  SB_ICE,
  SB_PLANT,
  SB_WOOD,
  SB_COAL,
  SB_SALT,
  SB_SUGAR,
  SB_GLASS,
  SB_IRON,
  SB_COPPER,
  SB_GOLD,
  SB_OXYGEN,
  SB_HYDROGEN,
  SB_NITROGEN,
  SB_CARBON_DIOXIDE,
  SB_HELIUM,
  SB_SULFUR,
  SB_CARBON,
  SB_ASH,
  SB_RUST,
  SB_ALCOHOL,
  SB_VINEGAR,
  SB_BAKING_SODA,
  SB_LIMESTONE,
  SB_WAX,
  SB_RUBBER,
  SB_PLASTIC,
  SB_BRICK,
  SB_SNOW,
  SB_FOG,
  SB_SPONGE,
  SB_SEED,
  SB_PAPER,
  SB_CERAMIC,
  SB_CLAY,
  /* Reaction products: simulated internally, not separate palette tools. */
  SB_BRINE,
  SB_SYRUP,
  SB_WET_SPONGE,
  SB_PATINA,
  /* Extra reaction products (internal only; the palette remains 45 elements). */
  SB_WET_WOOD,
  SB_PULP,
  SB_SLURRY,
  SB_BUBBLES,
  SB_SODA_SOLUTION,
  SB_DILUTED_ALCOHOL,
  SB_DILUTED_VINEGAR,
  SB_OIL_SPONGE,
  SB_MOLTEN_GLASS,
  SB_MOLTEN_IRON,
  SB_MOLTEN_COPPER,
  SB_MOLTEN_GOLD,
  SB_QUICKLIME,
  SB_CONFETTI,
  SB_GLITTER,
  SB_ASPHALT,
  SB_FOAM,
  /* New reaction products (not selectable palette entries). */
  SB_WET_BRICK,
  SB_MOLTEN_WAX,
  SB_CARAMEL,
  SB_SULFUR_DIOXIDE,
  SB_IRON_SULFIDE,
  SB_OILY_PAPER,
  SB_OILY_WOOD,
  SB_SYRUP_SPONGE,
  SB_DAMAGED_SPONGE,
  SB_PLASTIC_FLAKES,
  SB_SWOLLEN_RUBBER,
  SB_CARBON_MONOXIDE,
  SB_COPPER_OXIDE,
  /* Thermal and electrical simulation tools. */
  SB_HEATER,
  SB_COOLER,
  SB_LED,
  SB_RGB_LED,
  SB_BATTERY,
  SB_WIRE
} SANDBOX_MATERIAL;

#define SANDBOX_MATERIAL_COUNT 51
#define SANDBOX_PAGE_SIZE 15
#define SANDBOX_PAGE_COUNT 4
STATIC CONST UINT8 gSandboxPaletteMaterials[SANDBOX_MATERIAL_COUNT] = {
  SB_SAND, SB_WATER, SB_WALL, SB_MUD, SB_STONE,
  SB_FIRE, SB_STEAM, SB_SMOKE, SB_OIL, SB_LAVA,
  SB_ACID, SB_ICE, SB_PLANT, SB_WOOD, SB_COAL,
  SB_SALT, SB_SUGAR, SB_GLASS, SB_IRON, SB_COPPER,
  SB_GOLD, SB_OXYGEN, SB_HYDROGEN, SB_NITROGEN, SB_CARBON_DIOXIDE,
  SB_HELIUM, SB_SULFUR, SB_CARBON, SB_ASH, SB_RUST,
  SB_ALCOHOL, SB_VINEGAR, SB_BAKING_SODA, SB_LIMESTONE, SB_WAX,
  SB_RUBBER, SB_PLASTIC, SB_BRICK, SB_SNOW, SB_FOG,
  SB_SPONGE, SB_SEED, SB_PAPER, SB_CERAMIC, SB_CLAY,
  SB_HEATER, SB_COOLER, SB_LED, SB_RGB_LED, SB_BATTERY,
  SB_WIRE
};
#define SANDBOX_AMBIENT_TEMP 20
#define SANDBOX_MIN_TEMP (-100)
#define SANDBOX_MAX_TEMP 1800

STATIC UINT8 gSandboxCells[SANDBOX_GRID_W * SANDBOX_GRID_H];
STATIC INT16 gSandboxTemperature[SANDBOX_GRID_W * SANDBOX_GRID_H];
STATIC INT16 gSandboxTemperatureNext[SANDBOX_GRID_W * SANDBOX_GRID_H];
STATIC BOOLEAN gSandboxThermalReady = FALSE;
STATIC BOOLEAN gSandboxPoweredCells[SANDBOX_GRID_W * SANDBOX_GRID_H];
STATIC BOOLEAN gSandboxPowerVisited[SANDBOX_GRID_W * SANDBOX_GRID_H];
STATIC UINT16 gSandboxPowerQueue[SANDBOX_GRID_W * SANDBOX_GRID_H];
STATIC UINT8 gSandboxTool = SB_SAND;
STATIC BOOLEAN gSandboxPaused = FALSE;
STATIC UINT32 gSandboxRng = 0x73A91C5D;
STATIC UINT32 gSandboxTick = 0;
STATIC UINTN gSandboxPage = 0;

STATIC UINT32 g16Palette[16] = {
  RGB(0,0,0), RGB(0,0,170), RGB(0,170,0), RGB(0,170,170),
  RGB(170,0,0), RGB(170,0,170), RGB(170,85,0), RGB(170,170,170),
  RGB(85,85,85), RGB(85,85,255), RGB(85,255,85), RGB(85,255,255),
  RGB(255,85,85), RGB(255,85,255), RGB(255,255,85), RGB(255,255,255)
};

STATIC UINT32 gAnimFrames[MAX_ANIM_FRAMES][ANIM_W * ANIM_H];
STATIC UINTN gAnimFrameCount = 4, gEditFrameIdx = 0, gViewFrameIdx = 0;
STATIC BOOLEAN gAnimPlaying = FALSE;
STATIC UINTN gAnimSpeedDelay = 8, gAnimTickCount = 0;
STATIC UINT32 gAnimColor = RGB(255,255,255);

STATIC CONST CHAR16 *gJumpscareHexMessage[] = {
  L"6865792e2e206966207572652068657265207468656e",
  L"20692077616e7420746f206b6e6f7720746861742074",
  L"686973206a756d707363617265206973206465736967",
  L"6e656420666f722066756e2120627574206974732062",
  L"61642069206b6e6f772062757420692077616e742074",
  L"6f206b6e6f77207468617420746865726573206d6f72",
  L"65207468696e677320752063616e206d6f6469667920",
  L"696e2074686520636f646520626320697473206f7065",
  L"6e203b44"
};

STATIC CHAR16 gFileList[MAX_FILES][64];
STATIC UINTN gFileCount = 0;

STATIC CHAR16 gFMFileList[MAX_FILES][256];
STATIC BOOLEAN gFMFileIsDirectory[MAX_FILES];
STATIC UINTN gFMFileCount = 0;
STATIC INT32 gFMSelectedIndex = -1;
STATIC BOOLEAN gFMListLoaded = FALSE;
STATIC CHAR16 gFMCurrentPath[512] = L"";
STATIC INT32 gFMLastClickIndex = -1;
STATIC UINT64 gFMLastClickMs = 0;

STATIC CHAR16 gTermBuffer[TERM_LINES][TERM_COLS];
STATIC UINTN gTermLineCount = 0;
#define GUI_MATRIX_MAX_COLUMNS 256

STATIC BOOLEAN gGuiMatrixActive = FALSE;
STATIC INT32 gGuiMatrixDrops[GUI_MATRIX_MAX_COLUMNS];
STATIC UINT32 gGuiMatrixSeed = 0xA5C31E27U;

/* Scrollable command and TexLag documentation viewer. */
STATIC UINTN gHelpScroll = 0;
STATIC BOOLEAN gShellHelpActive = FALSE;

#define SHELL_HELP_LINES_PER_PAGE 12

STATIC CONST CHAR16 *gHelpLines[] = {
  L"UEFITEXT HELP",
  L"Use Top, Up, Down and Bottom to scroll.",
  L"Text Shell: SPACE next, BACKSPACE previous, ESC exit.",
  L"",
  L"[DESKTOP]",
  L"Open apps from the Start menu or taskbar.",
  L"Drag window title bars to move windows.",
  L"Use the title-bar buttons to minimize or maximize.",
  L"",
  L"[TEXT EDITOR]",
  L"Open the Text Editor to read or write text files.",
  L"File > Open loads an existing file.",
  L"File > Save As saves text with a chosen filename.",
  L"Edit > Find & Replace searches and changes text.",
  L"View controls word wrap and the minimap.",
  L"Syntax highlighting and encoding support are improvements",
  L"being added to the regular Text Editor.",
  L"",
  L"[FILES]",
  L"File Manager lists files on UEFI-accessible volumes.",
  L"UEFIText cannot browse Linux folders like /home directly.",
  L"Use a filesystem that is accessible through UEFI.",
  L"",
  L"[MUSIC]",
  L"Open PC Speaker Music to hear computer-generated tones.",
  L"The PC speaker uses the PIT timer.",
  L"",
  L"[GAMES AND UTILITIES]",
  L"Open apps from the Start menu or taskbar.",
  L"Use Settings to change supported desktop options.",
  L"",
  L"[TERMINAL COMMANDS]",
  L"help       Open this guide.",
  L"gui        Return to the desktop.",
  L"ls         List accessible files.",
  L"clear      Clear terminal output.",
  L"version    Show the version.",
  L"reboot     Restart the computer.",
  L"poweroff   Request shutdown.",
  L"badapple   Play fullscreen video with BadApple.wav audio.",
  L"",
  L"[IMPORTANT]",
  L"UEFIText is a UEFI application, not a full Linux OS.",
  L"Only use commands and features that are implemented.",
  L"TexLag was made but gone due to sanity reasons I WAS AT IN SANITY MODE SO BYE BYE TEXLAG I GUESS!!!!",
  L"",
  L"ends here i guess."
};

#define HELP_LINE_COUNT \
(sizeof(gHelpLines) / sizeof(gHelpLines[0]))

#define NEW_APP_COLOR_BG       RGB(24,31,45)
#define NEW_APP_COLOR_PANEL    RGB(30,41,59)
#define NEW_APP_COLOR_ACCENT   RGB(59,130,246)
#define NEW_APP_COLOR_GOOD     RGB(34,197,94)
#define NEW_APP_COLOR_WARN     RGB(234,179,8)
#define NEW_APP_COLOR_BAD      RGB(225,29,72)

#define NOTES_MAX_TEXT 8192
STATIC CHAR16 gNotesBuffer[NOTES_MAX_TEXT];
STATIC UINTN gNotesLen = 0;
STATIC CHAR16 gNotesFileName[64] = L"Notes.txt";
STATIC BOOLEAN gNotesDirty = FALSE;

#define IDE_MAX_TEXT 12288
STATIC CHAR16 gIDEBuffer[IDE_MAX_TEXT];
STATIC UINTN gIDELen = 0;
#define TL_MAX_DRAW_COMMANDS 64
#define TL_DRAW_TEXT_CAPACITY 128

typedef enum {
  TL_DRAW_TEXT,
  TL_DRAW_RECT,
  TL_DRAW_OUTLINE,
  TL_DRAW_CIRCLE,
  TL_DRAW_BALL,
  TL_DRAW_ELLIPSE,
  TL_DRAW_LINE,
  TL_DRAW_TRIANGLE
} TL_DRAW_KIND;

typedef struct {
  TL_DRAW_KIND Kind;
  INT32 X, Y, W, H;
  INT32 X2, Y2;
  INT32 VelocityX, VelocityY;
  BOOLEAN Holdable;
  UINT32 Color;
  CHAR16 Text[TL_DRAW_TEXT_CAPACITY];
} TL_DRAW_COMMAND;

STATIC TL_DRAW_COMMAND gTLDrawCommands[TL_MAX_DRAW_COMMANDS];
STATIC UINTN gTLDrawCommandCount = 0;
STATIC UINT32 gTLWindowBackground = RGB(24,31,45);
STATIC UINT32 gTLHoldMask = 0;
STATIC BOOLEAN gTLPhysicsEnabled = FALSE;
STATIC INT32 gTLHeldCommand = -1;
STATIC INT32 gTLHoldOffsetX = 0, gTLHoldOffsetY = 0;
STATIC INT32 gTLDragLastX = 0, gTLDragLastY = 0;
STATIC CHAR16 gIDEFileName[64] = L"main.c";
STATIC UINTN gIDECursor = 0;
STATIC BOOLEAN gIDEDirty = FALSE;

#define TETRIS_W 10
#define TETRIS_H 20
STATIC UINT8 gTetrisBoard[TETRIS_H][TETRIS_W];
STATIC INT32 gTetrisX = 3;
STATIC INT32 gTetrisY = 0;
STATIC UINT8 gTetrisPiece = 0;
STATIC UINT8 gTetrisNextPiece = 1;
STATIC UINT8 gTetrisRotation = 0;
STATIC UINT32 gTetrisScore = 0;
STATIC UINT32 gTetrisLines = 0;
STATIC UINT32 gTetrisLevel = 1;
STATIC UINT8 gTetrisLastSecond = 0;
STATIC BOOLEAN gTetrisGameOver = FALSE;
STATIC UINT32 gTetrisRandomState = 0x13579BDF;

typedef enum {
  COMMON_APP_CALENDAR,
  COMMON_APP_CLOCK,
  COMMON_APP_STOPWATCH,
  COMMON_APP_ABOUT
} COMMON_APP_TAB;
STATIC COMMON_APP_TAB gCommonAppTab = COMMON_APP_CALENDAR;

STATIC BOOLEAN gCalendarInitialized = FALSE;
STATIC UINT16 gCalendarYear = 2026;
STATIC UINT8 gCalendarMonth = 1;
STATIC UINT8 gCalendarSelectedDay = 1;

STATIC BOOLEAN gStopwatchRunning = FALSE;
STATIC UINT32 gStopwatchTicks = 0;
STATIC UINT8 gStopwatchLastSecond = 0;

STATIC UINT32 gWallpaperColor1 = RGB(30,41,59);
STATIC UINT32 gWallpaperColor2 = RGB(15,23,42);
STATIC UINTN gWallpaperMode = 0;
STATIC BOOLEAN gWallpaperAnimate = FALSE;
STATIC UINT32 gWallpaperPhase = 0;

STATIC UINT32 *gWallpaperCache = NULL;
STATIC UINTN   gWallpaperCacheW = 0, gWallpaperCacheH = 0;
STATIC BOOLEAN gWallpaperCacheDirty = TRUE;
STATIC UINT32  gWallpaperRebuilds = 0;

STATIC CHAR16 gRoboInput[96] = L"";
STATIC UINTN gRoboInputLen = 0;
STATIC CHAR16 gRoboLog[10][96];
STATIC UINTN gRoboLogCount = 0;
STATIC INT32 gTaskMgrSelected = -1;

STATIC BOOLEAN gJumpscareActive = FALSE;
STATIC UINT32 gJumpscareElapsedMs = 0;
STATIC UINT32 gJumpscareRandom = 0xA53C91E7;
STATIC BOOLEAN gJumpscareSoundPending = FALSE;
STATIC BOOLEAN gJumpscareMessage = FALSE;
STATIC UINT32 gJumpscareMessageTimer = 0;

STATIC UINTN gTaskbarScroll = 0;
STATIC UINTN gStartMenuScroll = 0;

STATIC INT32 gClipX0 = 0, gClipY0 = 0, gClipX1 = 1024, gClipY1 = 768;

/* Store state */
STATIC INT32 gStoreSelected = -1;

/* Browser state */
STATIC CHAR16 gBrowserUrl[BROWSER_URL_MAX] = L"";
STATIC UINTN gBrowserUrlLen = 0;
STATIC INT32 gBrowserPage = 0;

/* Office state */
STATIC INT32 gOfficeTab = 0;
STATIC CHAR16 gOfficeDocBuf[OFFICE_DOC_MAX] = L"";
STATIC UINTN gOfficeDocLen = 0;
STATIC CHAR16 gOfficeSheetBuf[OFFICE_SHEET_MAX] = L"";
STATIC UINTN gOfficeSheetLen = 0;
STATIC CHAR16 gOfficeSlideBuf[OFFICE_SLIDE_MAX] = L"";
STATIC UINTN gOfficeSlideLen = 0;

#define TILE_SHIFT  6
#define TILE_SIZE   (1 << TILE_SHIFT)
#define MAX_TILES_X ((2048 + TILE_SIZE - 1) / TILE_SIZE)
#define MAX_TILES_Y ((1280 + TILE_SIZE - 1) / TILE_SIZE)
STATIC UINT8 gDirtyBits[(MAX_TILES_X * MAX_TILES_Y + 7) / 8];

STATIC UINT32  gCursorSave[16][16];
STATIC INT32   gCursorSaveX = -1, gCursorSaveY = -1;
STATIC BOOLEAN gDesktopDirty = TRUE;
STATIC BOOLEAN gRedrawWindows = FALSE;

STATIC inline VOID MarkDirtyTile(INT32 tx, INT32 ty) {
  if (tx < 0 || ty < 0 || tx >= MAX_TILES_X || ty >= MAX_TILES_Y) return;
  INT32 bit = ty * MAX_TILES_X + tx;
  gDirtyBits[bit >> 3] |= (UINT8)(1u << (bit & 7));
}

STATIC VOID MarkDirtyRect(INT32 x0, INT32 y0, INT32 x1, INT32 y1) {
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 > (INT32)gScreenWidth)  x1 = (INT32)gScreenWidth;
  if (y1 > (INT32)gScreenHeight) y1 = (INT32)gScreenHeight;
  if (x0 >= x1 || y0 >= y1) return;
  INT32 tx0 = x0 >> TILE_SHIFT;
  INT32 ty0 = y0 >> TILE_SHIFT;
  INT32 tx1 = (x1 - 1) >> TILE_SHIFT;
  INT32 ty1 = (y1 - 1) >> TILE_SHIFT;
  for (INT32 ty = ty0; ty <= ty1; ty++)
    for (INT32 tx = tx0; tx <= tx1; tx++)
      MarkDirtyTile(tx, ty);
}

STATIC VOID SaveUnderCursor(INT32 cx, INT32 cy) {
  for (INT32 r = 0; r < 16; r++)
    for (INT32 c = 0; c < 16; c++) {
      INT32 px = cx + c, py = cy + r;
      if (px >= 0 && py >= 0 && px < (INT32)gScreenWidth && py < (INT32)gScreenHeight)
        gCursorSave[r][c] = gBackBuffer[py * gPixelsPerScanLine + px];
      else
        gCursorSave[r][c] = 0;
    }
    gCursorSaveX = cx;
  gCursorSaveY = cy;
}

STATIC VOID RestoreUnderCursor(VOID) {
  if (gCursorSaveX < 0) return;
  for (INT32 r = 0; r < 16; r++)
    for (INT32 c = 0; c < 16; c++) {
      INT32 px = gCursorSaveX + c, py = gCursorSaveY + r;
      if (px >= 0 && py >= 0 && px < (INT32)gScreenWidth && py < (INT32)gScreenHeight)
        gBackBuffer[py * gPixelsPerScanLine + px] = gCursorSave[r][c];
    }
    MarkDirtyRect(gCursorSaveX, gCursorSaveY, gCursorSaveX + 16, gCursorSaveY + 16);
  gCursorSaveX = -1;
  gCursorSaveY = -1;
}

typedef enum { FILEDLG_NONE, FILEDLG_OPEN, FILEDLG_SAVE } FILEDLG_MODE;
STATIC FILEDLG_MODE gFileDlgMode = FILEDLG_NONE;
STATIC INT32 gFileDlgSelected = -1;
STATIC CHAR16 gFileDlgName[64] = L"";
STATIC UINTN gFileDlgNameLen = 0;
STATIC INT32 gFileDlgPurpose = 0;

#define FD_P_EDITOR_LOAD    1
#define FD_P_EDITOR_SAVE    2
#define FD_P_NOTES_LOAD     3
#define FD_P_NOTES_SAVE     4
#define FD_P_PAINT_LOAD     5
#define FD_P_PAINT_SAVE     6
#define FD_P_IMAGE_LOAD     7
#define FD_P_HEX_LOAD       8
#define FD_P_TEXTTERM_LOAD  9
#define FD_P_IDE_LOAD      10
#define FD_P_IDE_SAVE      11
#define FD_P_SELECT_ONLY   12
#define FD_P_OFFICE_DOC_SAVE    13
#define FD_P_OFFICE_DOC_LOAD    14
#define FD_P_OFFICE_SHEET_SAVE  15
#define FD_P_OFFICE_SHEET_LOAD  16
#define FD_P_OFFICE_SLIDE_SAVE  17
#define FD_P_OFFICE_SLIDE_LOAD  18
#define FD_P_B64_SAVE           19
#define FD_P_B64_LOAD           20

STATIC UINTN gSettingClock24h = 1;
STATIC UINTN gSettingMouseSpeed = 1;
STATIC UINTN gSettingAnimations = 1;
STATIC UINTN gSettingSection = 0;

#define G2048_N 4
#define G2048_CELL 84
STATIC UINT32 g2048Board[G2048_N][G2048_N];
STATIC UINT32 g2048Score = 0, g2048Best = 0;
STATIC BOOLEAN g2048GameOver = FALSE, g2048Won = FALSE;
STATIC UINT32 g2048Rng = 0x12345678;

#define PONG_W 480
#define PONG_H 320
#define PONG_PW 8
#define PONG_PH 60
STATIC INT32 gPongPlayerY = 130, gPongAiY = 130;
STATIC INT32 gPongBallX = 240, gPongBallY = 160;
STATIC INT32 gPongBallVX = 5, gPongBallVY = 4;
STATIC UINT32 gPongScoreP = 0, gPongScoreA = 0;
STATIC BOOLEAN gPongGameOver = FALSE;

#define HEX_BYTES_PER_ROW 16
#define HEX_MAX_DUMP 8192
STATIC UINT8 gHexData[HEX_MAX_DUMP];
STATIC UINTN gHexLen = 0, gHexScroll = 0;
STATIC CHAR16 gHexFileName[64] = L"(no file)";

#define MS_W 12
#define MS_H 12
#define MS_MINES 20
#define MS_CELL 26
STATIC UINT8 gMSBoard[MS_H][MS_W];
STATIC UINT8 gMSState[MS_H][MS_W];
STATIC BOOLEAN gMSGameOver = FALSE, gMSWon = FALSE, gMSFirstClick = TRUE;
STATIC UINT32 gMSRng = 0xC0FFEE;

STATIC UINT32 gCP_R=128, gCP_G=128, gCP_B=128;
STATIC INT32  gCP_ActiveSlider = -1;
STATIC CHAR16 gCP_HexBuf[16] = L"#808080";

#define B64_BUF 4096
STATIC CHAR16 gB64Input[B64_BUF] = L"";
STATIC UINTN  gB64InputLen = 0;
STATIC CHAR16 gB64Output[B64_BUF * 2] = L"";
STATIC UINTN  gB64OutputLen = 0;

/* Hash tool state */
#define HASH_INPUT_MAX 1024
STATIC CHAR16 gHashInput[HASH_INPUT_MAX] = L"";
STATIC UINTN  gHashInputLen = 0;
STATIC CHAR16 gHashMd5Out[33]  = L"";
STATIC CHAR16 gHashSha1Out[41] = L"";

STATIC UINTN   gPwLen = 16;
STATIC BOOLEAN gPwUseUpper = TRUE, gPwUseLower = TRUE, gPwUseDigits = TRUE, gPwUseSymbols = FALSE;
STATIC CHAR16  gPwOutput[64] = L"";
STATIC UINT32  gPwRng = 0xBADC0DE;

STATIC UINTN   gPianoOctave = 4;
STATIC UINT32  gPianoToneFreq = 0;
STATIC UINTN   gPianoToneFrames = 0;
STATIC INT32   gPianoLastKey = -1;

typedef struct { UINT8 Rank; UINT8 Suit; BOOLEAN FaceUp; BOOLEAN Exists; } SOL_CARD;
STATIC SOL_CARD gSolStock[24]; STATIC INT32 gSolStockCount = 0;
STATIC SOL_CARD gSolWaste[24]; STATIC INT32 gSolWasteCount = 0;
STATIC SOL_CARD gSolFound[4][13]; STATIC INT32 gSolFoundCount[4] = {0,0,0,0};
STATIC SOL_CARD gSolTab[7][20]; STATIC INT32 gSolTabCount[7] = {0,0,0,0,0,0,0};
STATIC INT32    gSolSelPile = -1;
STATIC INT32    gSolSelIdx = -1;
STATIC UINT32   gSolRng = 0xDEADBEEF;
STATIC BOOLEAN  gSolWon = FALSE;

VOID ShowStartupScreen(VOID);
VOID ShowShutdownSequence(BOOLEAN IsReboot);
VOID TerminalPrint(IN CONST CHAR16 *Text);
VOID ExecuteCommandString(IN CONST CHAR16 *Cmd, IN BOOLEAN IsShell);
STATIC EFI_STATUS RunBadAppleFullscreen(VOID);
EFI_STATUS SaveFileToFS(IN CHAR16 *FileName, IN VOID *Buffer, IN UINTN BufferSize);
EFI_STATUS LoadFileFromFS(IN CHAR16 *FileName, IN VOID *Buffer, IN OUT UINTN *BufferSize);
VOID BringToFront(UEFI_WINDOW *Win);
VOID FileDialogOpen(FILEDLG_MODE mode, INT32 purpose);
VOID FileDialogRender(VOID);
BOOLEAN FileDialogHandleInput(BOOLEAN Click, BOOLEAN LastClick);

STATIC UEFI_WINDOW **gStoreTargets = NULL;
STATIC CONST CHAR16 **gStoreNames = NULL;
STATIC BOOLEAN *gStoreInstalled = NULL;
STATIC UINTN gStoreAppCount = 0;
STATIC UINTN gStoreAppCapacity = 0;

STATIC BOOLEAN StoreEnsureCapacity(UINTN Needed) {
  if (Needed <= gStoreAppCapacity) return TRUE;
  UINTN NewCap = gStoreAppCapacity ? gStoreAppCapacity * 2 : 16;
  while (NewCap < Needed) NewCap *= 2;
  UEFI_WINDOW **newTargets = NULL;
  CONST CHAR16 **newNames = NULL;
  BOOLEAN *newInstalled = NULL;
  if (EFI_ERROR(gBS->AllocatePool(EfiLoaderData, NewCap * sizeof(UEFI_WINDOW *), (VOID **)&newTargets))) return FALSE;
  if (EFI_ERROR(gBS->AllocatePool(EfiLoaderData, NewCap * sizeof(CONST CHAR16 *), (VOID **)&newNames))) { gBS->FreePool(newTargets); return FALSE; }
  if (EFI_ERROR(gBS->AllocatePool(EfiLoaderData, NewCap * sizeof(BOOLEAN), (VOID **)&newInstalled))) { gBS->FreePool(newTargets); gBS->FreePool(newNames); return FALSE; }
  for (UINTN i = 0; i < gStoreAppCount; i++) {
    newTargets[i] = gStoreTargets[i];
    newNames[i] = gStoreNames[i];
    newInstalled[i] = gStoreInstalled[i];
  }
  if (gStoreTargets) gBS->FreePool(gStoreTargets);
  if (gStoreNames) gBS->FreePool(gStoreNames);
  if (gStoreInstalled) gBS->FreePool(gStoreInstalled);
  gStoreTargets = newTargets;
  gStoreNames = newNames;
  gStoreInstalled = newInstalled;
  gStoreAppCapacity = NewCap;
  return TRUE;
}

STATIC VOID StoreAdd(UEFI_WINDOW *Win, CONST CHAR16 *Name) {
  if (!Win || !Name) return;
  if (!StoreEnsureCapacity(gStoreAppCount + 1)) return;
  gStoreTargets[gStoreAppCount] = Win;
  gStoreNames[gStoreAppCount] = Name;
  gStoreInstalled[gStoreAppCount] = FALSE;
  gStoreAppCount++;
}

VOID RenderEditor(UEFI_WINDOW *Win); BOOLEAN InputEditor(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderPaint(UEFI_WINDOW *Win); BOOLEAN InputPaint(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderFileManager(UEFI_WINDOW *Win); BOOLEAN InputFileManager(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderFindReplace(UEFI_WINDOW *Win); BOOLEAN InputFindReplace(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderAnimEdit(UEFI_WINDOW *Win); BOOLEAN InputAnimEdit(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderAnimView(UEFI_WINDOW *Win); BOOLEAN InputAnimView(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderCalc(UEFI_WINDOW *Win); BOOLEAN InputCalc(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderSysInfo(UEFI_WINDOW *Win); BOOLEAN InputSysInfo(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderSnake(UEFI_WINDOW *Win); BOOLEAN InputSnake(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderTextTerm(UEFI_WINDOW *Win); BOOLEAN InputTextTerm(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderDiskUtil(UEFI_WINDOW *Win); BOOLEAN InputDiskUtil(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderRoboChat(UEFI_WINDOW *Win); BOOLEAN InputRoboChat(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderTaskManager(UEFI_WINDOW *Win); BOOLEAN InputTaskManager(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID PollNewAppsKeyboard(VOID);
VOID RenderNewWallpaper(VOID);
VOID RenderNotes(UEFI_WINDOW *Win); BOOLEAN InputNotes(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderTexLagApp(UEFI_WINDOW *Win);
BOOLEAN InputTexLagApp(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderMiniIDE(UEFI_WINDOW *Win); BOOLEAN InputMiniIDE(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderHelp(UEFI_WINDOW *Win); BOOLEAN InputHelp(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderTetris(UEFI_WINDOW *Win); BOOLEAN InputTetris(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderCommonApps(UEFI_WINDOW *Win); BOOLEAN InputCommonApps(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderSandbox(UEFI_WINDOW *Win);
BOOLEAN InputSandbox(
  UEFI_WINDOW *Win,
  INT32 MX,
  INT32 MY,
  BOOLEAN Click,
  BOOLEAN Last
);
STATIC VOID UpdateSandbox(VOID);

#define IMAGE_VIEW_W 250
#define IMAGE_VIEW_H 180
STATIC UINT32 gImageViewerCanvas[PAINT_W * PAINT_H];
STATIC CHAR16 gImageViewerFileName[64] = L"Image.pnt";
STATIC BOOLEAN gImageViewerLoaded = FALSE;
STATIC INT32 gImageViewerZoom = 1;

#define UARCH_MAX_FILES 8
#define UARCH_NAME_LEN  64
#define UARCH_MAGIC     0x55415243u
typedef struct { UINT32 Magic; UINT32 FileCount; } UARCH_HEADER;
typedef struct { CHAR16 FileName[UARCH_NAME_LEN]; UINT32 FileSize; } UARCH_ENTRY;
STATIC CHAR16 gArchiveName[64] = L"Bundle.uarch";
STATIC BOOLEAN gArchiveStatusGood = FALSE;

#define CLIPBOARD_HISTORY 8
#define CLIPBOARD_TEXT_MAX 1024
STATIC CHAR16 gClipboardHistory[CLIPBOARD_HISTORY][CLIPBOARD_TEXT_MAX];
STATIC UINTN gClipboardCount = 0;
STATIC INT32 gClipboardSelected = -1;

typedef enum { UNIT_BYTES, UNIT_TEMPERATURE } UNIT_MODE;
STATIC UNIT_MODE gUnitMode = UNIT_BYTES;
STATIC CHAR16 gUnitInput[32] = L"1";
STATIC UINTN gUnitInputLen = 1;

STATIC CHAR16 gSearchQuery[64] = L"";
STATIC UINTN gSearchQueryLen = 0;
STATIC CHAR16 gSearchResults[MAX_FILES][64];
STATIC UINTN gSearchResultCount = 0;
STATIC BOOLEAN gSearchDone = FALSE;

STATIC BOOLEAN gMusicPlaying = FALSE;

STATIC CHAR16 gEasterSequence[] = L"uefitext1337";
STATIC UINTN gEasterSequencePos = 0;
STATIC BOOLEAN gEasterEggUnlocked = FALSE;

VOID ResetTetris(VOID);
VOID UpdateTetris(VOID);
VOID RenderImageViewer(UEFI_WINDOW *Win); BOOLEAN InputImageViewer(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderArchive(UEFI_WINDOW *Win); BOOLEAN InputArchive(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderClipboard(UEFI_WINDOW *Win); BOOLEAN InputClipboard(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderUnitConverter(UEFI_WINDOW *Win); BOOLEAN InputUnitConverter(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderSearch(UEFI_WINDOW *Win); BOOLEAN InputSearch(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderMusic(UEFI_WINDOW *Win); BOOLEAN InputMusic(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderEasterEgg(UEFI_WINDOW *Win); BOOLEAN InputEasterEgg(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderSettings(UEFI_WINDOW *Win); BOOLEAN InputSettings(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID Render2048(UEFI_WINDOW *Win); BOOLEAN Input2048(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderPong(UEFI_WINDOW *Win); BOOLEAN InputPong(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderHexViewer(UEFI_WINDOW *Win); BOOLEAN InputHexViewer(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderMinesweeper(UEFI_WINDOW *Win); BOOLEAN InputMinesweeper(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderColorPicker(UEFI_WINDOW *Win); BOOLEAN InputColorPicker(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID UpdatePong(VOID);
VOID RenderBase64(UEFI_WINDOW *Win); BOOLEAN InputBase64(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderHash(UEFI_WINDOW *Win); BOOLEAN InputHash(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderPasswordGen(UEFI_WINDOW *Win); BOOLEAN InputPasswordGen(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderPiano(UEFI_WINDOW *Win); BOOLEAN InputPiano(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderSolitaire(UEFI_WINDOW *Win); BOOLEAN InputSolitaire(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID PianoStartNote(UINT32 Freq); VOID PianoStopNote(VOID);
VOID UpdatePianoTick(VOID);
VOID ScarletFireStart(VOID);
VOID ScarletFireStop(VOID);
VOID UpdateScarletFire(VOID);
VOID SolNewGame(VOID);
VOID RenderStore(UEFI_WINDOW *Win); BOOLEAN InputStore(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderBrowser(UEFI_WINDOW *Win); BOOLEAN InputBrowser(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);
VOID RenderOffice(UEFI_WINDOW *Win); BOOLEAN InputOffice(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last);

STATIC UEFI_WINDOW gEditorWin   = {40,40,580,420,40,40,580,420,FALSE,FALSE,FALSE,FALSE,0,0,L"Text Editor",RenderEditor,InputEditor};
STATIC UEFI_WINDOW gPaintWin    = {180,50,480,420,180,50,480,420,FALSE,FALSE,FALSE,FALSE,0,0,L"Paint",RenderPaint,InputPaint};
STATIC UEFI_WINDOW gFileWin     = {260,100,380,300,260,100,380,300,FALSE,FALSE,FALSE,FALSE,0,0,L"File Manager",RenderFileManager,InputFileManager};
STATIC UEFI_WINDOW gFindWin     = {200,150,320,140,200,150,320,140,FALSE,FALSE,FALSE,FALSE,0,0,L"Find & Replace",RenderFindReplace,InputFindReplace};
STATIC UEFI_WINDOW gAnimEditWin = {100,60,400,360,100,60,400,360,FALSE,FALSE,FALSE,FALSE,0,0,L"Animation Editor",RenderAnimEdit,InputAnimEdit};
STATIC UEFI_WINDOW gAnimViewWin = {520,80,280,260,520,80,280,260,FALSE,FALSE,FALSE,FALSE,0,0,L"Animation Viewer",RenderAnimView,InputAnimView};
STATIC UEFI_WINDOW gCalcWin     = {300,180,220,260,300,180,220,260,FALSE,FALSE,FALSE,FALSE,0,0,L"Calculator",RenderCalc,InputCalc};
STATIC UEFI_WINDOW gSysInfoWin  = {150,100,360,220,150,100,360,220,FALSE,FALSE,FALSE,FALSE,0,0,L"System Info",RenderSysInfo,InputSysInfo};
STATIC UEFI_WINDOW gSnakeWin    = {180,120,280,280,180,120,280,280,FALSE,FALSE,FALSE,FALSE,0,0,L"Snake Game",RenderSnake,InputSnake};
STATIC UEFI_WINDOW gTextTermWin = {80,80,480,300,80,80,480,300,FALSE,FALSE,FALSE,FALSE,0,0,L"Terminal",RenderTextTerm,InputTextTerm};
STATIC UEFI_WINDOW gDiskUtilWin = {240,110,420,260,240,110,420,260,FALSE,FALSE,FALSE,FALSE,0,0,L"Disk Utility",RenderDiskUtil,InputDiskUtil};
STATIC UEFI_WINDOW gRoboChatWin = {230,120,440,330,230,120,440,330,FALSE,FALSE,FALSE,FALSE,0,0,L"Robot Chat",RenderRoboChat,InputRoboChat};
STATIC UEFI_WINDOW gTaskMgrWin = {170,60,520,410,170,60,520,410,FALSE,FALSE,FALSE,FALSE,0,0,L"Task Manager",RenderTaskManager,InputTaskManager};
STATIC UEFI_WINDOW gNotesWin = {120,70,520,380,120,70,520,380,FALSE,FALSE,FALSE,FALSE,0,0,L"Notes",RenderNotes,InputNotes};
STATIC UEFI_WINDOW gSandboxWin = {
  180, 70, 620, 470,
  180, 70, 620, 470,
  FALSE, FALSE, FALSE, FALSE, 0, 0,
  L"Sandbox", RenderSandbox, InputSandbox
};

STATIC UEFI_WINDOW gTexLagAppWin = {
  190,90,620,440,190,90,620,440,
  FALSE,FALSE,FALSE,FALSE,0,0,
  L"TexLag App",RenderTexLagApp,InputTexLagApp
};
STATIC UEFI_WINDOW gMiniIDEWin = {70,45,720,500,70,45,720,500,FALSE,FALSE,FALSE,FALSE,0,0,L"Mini IDE",RenderMiniIDE,InputMiniIDE};
STATIC UEFI_WINDOW gHelpWin = {150,45,720,620,150,45,720,620,FALSE,FALSE,FALSE,FALSE,0,0,L"UEFIText Help",RenderHelp,InputHelp};
STATIC UEFI_WINDOW gTetrisWin = {170,60,390,520,170,60,390,520,FALSE,FALSE,FALSE,FALSE,0,0,L"Tetris",RenderTetris,InputTetris};
STATIC UEFI_WINDOW gCommonAppsWin = {210,120,500,320,210,120,500,320,FALSE,FALSE,FALSE,FALSE,0,0,L"Common Apps",RenderCommonApps,InputCommonApps};
STATIC UEFI_WINDOW gImageViewerWin = {160,80,420,320,160,80,420,320,FALSE,FALSE,FALSE,FALSE,0,0,L"Image Viewer",RenderImageViewer,InputImageViewer};
STATIC UEFI_WINDOW gArchiveWin = {180,100,460,300,180,100,460,300,FALSE,FALSE,FALSE,FALSE,0,0,L"File Archive",RenderArchive,InputArchive};
STATIC UEFI_WINDOW gClipboardWin = {190,90,500,330,190,90,500,330,FALSE,FALSE,FALSE,FALSE,0,0,L"Clipboard",RenderClipboard,InputClipboard};
STATIC UEFI_WINDOW gUnitConverterWin = {220,120,400,280,220,120,400,280,FALSE,FALSE,FALSE,FALSE,0,0,L"Unit Converter",RenderUnitConverter,InputUnitConverter};
STATIC UEFI_WINDOW gSearchWin = {150,90,560,360,150,90,560,360,FALSE,FALSE,FALSE,FALSE,0,0,L"Search",RenderSearch,InputSearch};
STATIC UEFI_WINDOW gMusicWin = {220,130,400,250,220,130,400,250,FALSE,FALSE,FALSE,FALSE,0,0,L"PC PIT Music",RenderMusic,InputMusic};
STATIC UEFI_WINDOW gEasterEggWin = {300,180,400,250,300,180,400,250,FALSE,FALSE,FALSE,FALSE,0,0,L"what in the world did u came from? o_o",RenderEasterEgg,InputEasterEgg};
STATIC UEFI_WINDOW gSettingsWin = {180,70,620,470,180,70,620,470,FALSE,FALSE,FALSE,FALSE,0,0,L"Settings",RenderSettings,InputSettings};
STATIC UEFI_WINDOW g2048Win = {300,80,420,500,300,80,420,500,FALSE,FALSE,FALSE,FALSE,0,0,L"2048",Render2048,Input2048};
STATIC UEFI_WINDOW gPongWin = {260,140,520,420,260,140,520,420,FALSE,FALSE,FALSE,FALSE,0,0,L"Pong",RenderPong,InputPong};
STATIC UEFI_WINDOW gHexWin = {120,70,720,500,120,70,720,500,FALSE,FALSE,FALSE,FALSE,0,0,L"Hex Viewer",RenderHexViewer,InputHexViewer};
STATIC UEFI_WINDOW gMSWin = {260,90,420,460,260,90,420,460,FALSE,FALSE,FALSE,FALSE,0,0,L"Minesweeper",RenderMinesweeper,InputMinesweeper};
STATIC UEFI_WINDOW gCPWin = {320,130,400,340,320,130,400,340,FALSE,FALSE,FALSE,FALSE,0,0,L"Color Picker",RenderColorPicker,InputColorPicker};
STATIC UEFI_WINDOW gB64Win = {260,120,500,400,260,120,500,400,FALSE,FALSE,FALSE,FALSE,0,0,L"Base64 Tool",RenderBase64,InputBase64};
STATIC UEFI_WINDOW gHashWin = {220,140,620,320,220,140,620,320,FALSE,FALSE,FALSE,FALSE,0,0,L"Hash Tool",RenderHash,InputHash};
STATIC UEFI_WINDOW gPwWin  = {280,140,440,320,280,140,440,320,FALSE,FALSE,FALSE,FALSE,0,0,L"Password Generator",RenderPasswordGen,InputPasswordGen};
STATIC UEFI_WINDOW gPianoWin = {180,180,660,260,180,180,660,260,FALSE,FALSE,FALSE,FALSE,0,0,L"Piano",RenderPiano,InputPiano};
STATIC UEFI_WINDOW gSolWin = {120,60,790,560,120,60,790,560,FALSE,FALSE,FALSE,FALSE,0,0,L"Solitaire",RenderSolitaire,InputSolitaire};
STATIC UEFI_WINDOW gStoreWin = {200,90,600,460,200,90,600,460,FALSE,FALSE,FALSE,FALSE,0,0,L"Store",RenderStore,InputStore};
STATIC UEFI_WINDOW gBrowserWin = {140,80,700,500,140,80,700,500,FALSE,FALSE,FALSE,FALSE,0,0,L"Browser",RenderBrowser,InputBrowser};
STATIC UEFI_WINDOW gOfficeWin = {100,60,780,540,100,60,780,540,FALSE,FALSE,FALSE,FALSE,0,0,L"Office",RenderOffice,InputOffice};

typedef struct {
  UEFI_WINDOW  *Win;
  CONST CHAR16 *BarName;
  BOOLEAN       InBar;
  BOOLEAN       InMenu;
} APP_REG;

STATIC APP_REG gAppRegistry[] = {
  { &gEditorWin,      L"Editor",    TRUE,  TRUE  },
  { &gPaintWin,       L"Paint",     TRUE,  TRUE  },
  { &gCalcWin,        L"Calc",      TRUE,  TRUE  },
  { &gStoreWin,       L"Store",     TRUE,  TRUE  },
  { &gBrowserWin,     L"Browser",   TRUE,  TRUE  },
  { &gSettingsWin,    L"Settings",  TRUE,  TRUE  },
  { &gFileWin,        L"Files",     TRUE,  TRUE  },
  { &gFindWin,        NULL,         FALSE, FALSE },
  { &gAnimEditWin,    L"AnimE",     TRUE,  FALSE },
  { &gAnimViewWin,    L"AnimV",     TRUE,  FALSE },
  { &gSysInfoWin,     L"SysInfo",   TRUE,  FALSE },
  { &gSnakeWin,       L"Snake",     TRUE,  FALSE },
  { &gTextTermWin,    L"Terminal",  TRUE,  TRUE  },
  // { &gMiniIDEWin,     L"Mini IDE",  TRUE,  TRUE  }, texlag experimental that i dont want option for u!
  // { &gTexLagAppWin,   L"TexLag App", TRUE, FALSE },
  { &gDiskUtilWin,    L"Disk",      TRUE,  FALSE },
  { &gRoboChatWin,    L"Robo",      TRUE,  FALSE },
  { &gTaskMgrWin,     L"TaskMgr",   TRUE,  FALSE },
  { &gNotesWin,       L"Notes",     TRUE,  FALSE },
  { &gSandboxWin, L"Sandbox",       TRUE, TRUE   },
  { &gHelpWin,        L"Help",      TRUE,  TRUE  },
  { &gTetrisWin,      L"Tetris",    TRUE,  FALSE },
  { &gCommonAppsWin,  L"Common",    TRUE,  FALSE },
  { &gImageViewerWin, L"ImgView",   TRUE,  FALSE },
  { &gArchiveWin,     L"Archive",   TRUE,  FALSE },
  { &gClipboardWin,   L"Clipboard", TRUE,  FALSE },
  { &gUnitConverterWin, L"Convert", TRUE,  FALSE },
  { &gSearchWin,      L"Search",    TRUE,  FALSE },
  { &gMusicWin,       L"Music",     TRUE,  FALSE },
  { &gEasterEggWin,   NULL,         FALSE, FALSE },
  { &g2048Win,        L"2048",      TRUE,  FALSE },
  { &gPongWin,        L"Pong",      TRUE,  FALSE },
  { &gHexWin,         L"HexView",   TRUE,  FALSE },
  { &gMSWin,          L"Mines",     TRUE,  FALSE },
  { &gCPWin,          L"ColorPick", TRUE,  FALSE },
  { &gB64Win,         L"Base64",    TRUE,  FALSE },
  { &gHashWin,        L"Hash",      TRUE,  FALSE },
  { &gPwWin,          L"PwGen",     TRUE,  FALSE },
  { &gPianoWin,       L"Piano",     TRUE,  FALSE },
  { &gSolWin,         L"Solitaire", TRUE,  FALSE },
  { &gOfficeWin,      L"Office",    TRUE,  FALSE },
};
#define APP_COUNT (sizeof(gAppRegistry) / sizeof(gAppRegistry[0]))

STATIC UEFI_WINDOW *gWinOrder[MAX_WINDOWS];

STATIC VOID InitWindowRegistry(VOID) {
  gWindowCount = 0;

  for (UINTN i = 0; i < APP_COUNT &&
    gWindowCount < MAX_WINDOWS; i++) {
    if (gAppRegistry[i].Win) {
      gWinOrder[gWindowCount++] = gAppRegistry[i].Win;
    }
    }

    /* Sandbox is the permanent bottom window. */
    for (UINTN i = 0; i < gWindowCount; i++) {
      if (gWinOrder[i] == &gSandboxWin) {
        UEFI_WINDOW *Sandbox = gWinOrder[i];

        for (UINTN j = i; j > 0; j--) {
          gWinOrder[j] = gWinOrder[j - 1];
        }

        gWinOrder[0] = Sandbox;
        break;
      }
    }
}

STATIC BOOLEAN IsTopWindow(UEFI_WINDOW *Win) {
  return Win && gWindowCount && gWinOrder[gWindowCount - 1] == Win;
}

STATIC UINT32 JumpscareRandom(VOID) {
  gJumpscareRandom = gJumpscareRandom * 1664525u + 1013904223u;
  return gJumpscareRandom;
}

STATIC UINTN GetTaskbarVisibleCount(VOID) {
  INT32 AvailableWidth = (INT32)gScreenWidth - TASKBAR_START_W - TASKBAR_SCROLL_W * 2
  - TASKBAR_CLOCK_W - TASKBAR_POWER_W - 20;
  if (AvailableWidth <= 0) return 1;
  UINTN Count = (UINTN)(AvailableWidth / TASKBAR_BUTTON_W);
  if (Count == 0) Count = 1;
  return Count;
}

STATIC CONST UINT8 MOUSE_CURSOR_16x16[16][16] = {
  {1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
  {1,2,1,0,0,0,0,0,0,0,0,0,0,0,0,0},
  {1,2,2,1,0,0,0,0,0,0,0,0,0,0,0,0},
  {1,2,2,2,1,0,0,0,0,0,0,0,0,0,0,0},
  {1,2,2,2,2,1,0,0,0,0,0,0,0,0,0,0},
  {1,2,2,2,2,2,1,0,0,0,0,0,0,0,0,0},
  {1,2,2,2,2,2,2,1,0,0,0,0,0,0,0,0},
  {1,2,2,2,2,2,2,2,1,0,0,0,0,0,0,0},
  {1,2,2,2,2,2,2,2,2,1,0,0,0,0,0,0},
  {1,2,2,2,2,2,1,1,1,1,0,0,0,0,0,0},
  {1,2,2,1,2,2,1,0,0,0,0,0,0,0,0,0},
  {1,2,1,0,1,2,2,1,0,0,0,0,0,0,0,0},
  {1,1,0,0,0,1,2,2,1,0,0,0,0,0,0,0},
  {0,0,0,0,0,0,1,2,2,1,0,0,0,0,0,0},
  {0,0,0,0,0,0,0,1,1,0,0,0,0,0,0,0},
  {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}
};

STATIC CONST UINT8 FONT_8x8[128][8] = {
  [' ']={0,0,0,0,0,0,0,0},['!']={0x18,0x18,0x18,0x18,0x18,0,0x18,0},
  ['"']={0x6C,0x6C,0x6C,0,0,0,0,0},['#']={0x6C,0x6C,0xFE,0x6C,0xFE,0x6C,0x6C,0},
  ['$']={0x18,0x3E,0x60,0x3C,6,0x7C,0x18,0},['%']={0,0xC6,0xCC,0x18,0x30,0x66,0xC6,0},
  ['&']={0x38,0x6C,0x38,0x76,0xDC,0xCC,0x76,0},['\'']={0x18,0x18,0x30,0,0,0,0,0},
  ['(']={0x0C,0x18,0x30,0x30,0x30,0x18,0x0C,0},[')']={0x30,0x18,0x0C,0x0C,0x0C,0x18,0x30,0},
  ['*']={0,0x66,0x3C,0xFF,0x3C,0x66,0,0},['+']={0,0x18,0x18,0x7E,0x18,0x18,0,0},
  [',']={0,0,0,0,0,0x18,0x18,0x30},['-']={0,0,0,0x7E,0,0,0,0},
  ['.']={0,0,0,0,0,0x18,0x18,0},['/']={0,6,0x0C,0x18,0x30,0x60,0,0},
  ['0']={0x3C,0x66,0x6E,0x76,0x66,0x66,0x3C,0},['1']={0x18,0x38,0x18,0x18,0x18,0x18,0x7E,0},
  ['2']={0x3C,0x66,6,0x1C,0x30,0x60,0x7E,0},['3']={0x3C,0x66,6,0x1C,6,0x66,0x3C,0},
  ['4']={0x1C,0x3C,0x6C,0xCC,0xFE,0x0C,0x1E,0},['5']={0x7E,0x60,0x7C,6,6,0x66,0x3C,0},
  ['6']={0x3C,0x60,0x7C,0x66,0x66,0x66,0x3C,0},['7']={0x7E,6,0x0C,0x18,0x30,0x30,0x30,0},
  ['8']={0x3C,0x66,0x66,0x3C,0x66,0x66,0x3C,0},['9']={0x3C,0x66,0x66,0x3E,6,0x0C,0x38,0},
  [':']={0,0x18,0x18,0,0,0x18,0x18,0},[';']={0,0x18,0x18,0,0,0x18,0x18,0x30},
  ['<']={6,0x0C,0x18,0x30,0x18,0x0C,6,0},['=']={0,0,0x7E,0,0,0x7E,0,0},
  ['>']={0x60,0x30,0x18,0x0C,0x18,0x30,0x60,0},['?']={0x3C,0x66,6,0x0C,0x18,0,0x18,0},
  ['@']={0x7C,0x82,0x9A,0xAA,0xAA,0x9E,0x7C,0},
  ['A']={0x18,0x3C,0x66,0x66,0x7E,0x66,0x66,0},['B']={0x7C,0x66,0x66,0x7C,0x66,0x66,0x7C,0},
  ['C']={0x3C,0x66,0x60,0x60,0x60,0x66,0x3C,0},['D']={0x78,0x6C,0x66,0x66,0x66,0x6C,0x78,0},
  ['E']={0x7E,0x60,0x60,0x7C,0x60,0x60,0x7E,0},['F']={0x7E,0x60,0x60,0x7C,0x60,0x60,0x60,0},
  ['G']={0x3C,0x66,0x60,0x6E,0x66,0x66,0x3C,0},['H']={0x66,0x66,0x66,0x7E,0x66,0x66,0x66,0},
  ['I']={0x3C,0x18,0x18,0x18,0x18,0x18,0x3C,0},['J']={6,6,6,6,6,0x66,0x3C,0},
  ['K']={0x66,0x6C,0x78,0x70,0x78,0x6C,0x66,0},['L']={0x60,0x60,0x60,0x60,0x60,0x60,0x7E,0},
  ['M']={0x63,0x77,0x7F,0x6B,0x63,0x63,0x63,0},['N']={0x66,0x76,0x7E,0x7E,0x6E,0x66,0x66,0},
  ['O']={0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0},['P']={0x7C,0x66,0x66,0x7C,0x60,0x60,0x60,0},
  ['Q']={0x3C,0x66,0x66,0x66,0x6A,0x6C,0x36,0},['R']={0x7C,0x66,0x66,0x7C,0x6C,0x66,0x66,0},
  ['S']={0x3C,0x66,0x60,0x3C,6,0x66,0x3C,0},['T']={0x7E,0x18,0x18,0x18,0x18,0x18,0x18,0},
  ['U']={0x66,0x66,0x66,0x66,0x66,0x66,0x3C,0},['V']={0x66,0x66,0x66,0x66,0x66,0x3C,0x18,0},
  ['W']={0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0},['X']={0x66,0x66,0x3C,0x18,0x3C,0x66,0x66,0},
  ['Y']={0x66,0x66,0x66,0x3C,0x18,0x18,0x18,0},['Z']={0x7E,6,0x0C,0x18,0x30,0x60,0x7E,0},
  ['[']={0x3C,0x30,0x30,0x30,0x30,0x30,0x3C,0},['\\']={0,0x60,0x30,0x18,0x0C,6,0,0},
  [']']={0x3C,0x0C,0x0C,0x0C,0x0C,0x0C,0x3C,0},['^']={0x18,0x3C,0x66,0,0,0,0,0},
  ['_']={0,0,0,0,0,0,0xFF,0},['`']={0x30,0x18,0x0C,0,0,0,0,0},
  ['a']={0,0,0x3C,6,0x3E,0x66,0x3E,0},['b']={0x60,0x60,0x7C,0x66,0x66,0x66,0x7C,0},
  ['c']={0,0,0x3C,0x60,0x60,0x60,0x3C,0},['d']={6,6,0x3E,0x66,0x66,0x66,0x3E,0},
  ['e']={0,0,0x3C,0x66,0x7E,0x60,0x3C,0},['f']={0x1C,0x30,0x7C,0x30,0x30,0x30,0x30,0},
  ['g']={0,0,0x3E,0x66,0x66,0x3E,6,0x3C},['h']={0x60,0x60,0x7C,0x66,0x66,0x66,0x66,0},
  ['i']={0x18,0,0x38,0x18,0x18,0x18,0x3C,0},['j']={0x0C,0,0x1C,0x0C,0x0C,0x0C,0x0C,0x38},
  ['k']={0x60,0x60,0x66,0x6C,0x78,0x6C,0x66,0},['l']={0x38,0x18,0x18,0x18,0x18,0x18,0x3C,0},
  ['m']={0,0,0x6C,0x7E,0x54,0x54,0x54,0},['n']={0,0,0x7C,0x66,0x66,0x66,0x66,0},
  ['o']={0,0,0x3C,0x66,0x66,0x66,0x3C,0},['p']={0,0,0x7C,0x66,0x66,0x7C,0x60,0x60},
  ['q']={0,0,0x3E,0x66,0x66,0x3E,6,6},['r']={0,0,0x5C,0x66,0x60,0x60,0x60,0},
  ['s']={0,0,0x3E,0x60,0x3C,6,0x7C,0},['t']={0x30,0x30,0x7C,0x30,0x30,0x30,0x1C,0},
  ['u']={0,0,0x66,0x66,0x66,0x66,0x3E,0},['v']={0,0,0x66,0x66,0x66,0x3C,0x18,0},
  ['w']={0,0,0x63,0x6B,0x7F,0x3E,0x36,0},['x']={0,0,0x66,0x3C,0x18,0x3C,0x66,0},
  ['y']={0,0,0x66,0x66,0x66,0x3E,0x0C,0x78},['z']={0,0,0x7E,0x0C,0x18,0x30,0x7E,0},
  ['{']={0x0E,0x18,0x18,0x70,0x18,0x18,0x0E,0},['|']={0x18,0x18,0x18,0,0x18,0x18,0x18,0},
  ['}']={0x70,0x18,0x18,0x0E,0x18,0x18,0x70,0},['~']={0x76,0xDC,0,0,0,0,0,0}
};




/* UEFIText has one built-in font: the original 8x8 glyph set. */
STATIC UINTN gFontScale = 1;

STATIC INT32 CharW(VOID) {
  return 8 * (INT32)gFontScale;
}
STATIC INT32 CharH(VOID) {
  return 8 * (INT32)gFontScale;
}
STATIC INT32 TextW(CONST CHAR16 *s) {
  if (!s) return 0;
  return (INT32)StrLen(s) * CharW();
}

STATIC VOID StoreInit(VOID) {
  gStoreAppCount = 0;
  StoreAdd(&gNotesWin,      L"Notes");
  StoreAdd(&gOfficeWin,     L"UEFIText Office");
  StoreAdd(&gTetrisWin,     L"Tetris");
  StoreAdd(&gSnakeWin,      L"Snake");
  StoreAdd(&g2048Win,       L"2048");
  StoreAdd(&gPongWin,       L"Pong");
  StoreAdd(&gMSWin,         L"Minesweeper");
  StoreAdd(&gSolWin,        L"Solitaire");
  StoreAdd(&gMusicWin,      L"PC Speaker Music");
  StoreAdd(&gPianoWin,      L"Piano");
  StoreAdd(&gHashWin,       L"Hash Tool");
}


STATIC BOOLEAN IsInRect(INT32 X, INT32 Y, INT32 RX, INT32 RY, INT32 RW, INT32 RH) {
  return (X >= RX && X < RX + RW && Y >= RY && Y < RY + RH);
}

STATIC VOID FastDrawPixel(INT32 x, INT32 y, UINT32 color) {
  if (x >= gClipX0 && y >= gClipY0 && x < gClipX1 && y < gClipY1) {
    MarkDirtyTile(x >> TILE_SHIFT, y >> TILE_SHIFT);
    gBackBuffer[y * gPixelsPerScanLine + x] = color;
  }
}

VOID DrawRect(INT32 x, INT32 y, INT32 w, INT32 h, UINT32 color) {
  if (w <= 0 || h <= 0) return;
  INT32 x0 = x < gClipX0 ? gClipX0 : x;
  INT32 y0 = y < gClipY0 ? gClipY0 : y;
  INT32 x1 = x + w; if (x1 > gClipX1) x1 = gClipX1;
  INT32 y1 = y + h; if (y1 > gClipY1) y1 = gClipY1;
  INT32 rw = x1 - x0;
  if (rw <= 0) return;
  MarkDirtyRect(x0, y0, x1, y1);
  for (INT32 r = y0; r < y1; r++) {
    UINT32 *row = &gBackBuffer[r * gPixelsPerScanLine + x0];
    for (INT32 c = 0; c < rw; c++) row[c] = color;
  }
}

STATIC VOID SetClip(INT32 x, INT32 y, INT32 w, INT32 h) {
  gClipX0 = x < 0 ? 0 : x;
  gClipY0 = y < 0 ? 0 : y;
  gClipX1 = x + w; if (gClipX1 > (INT32)gScreenWidth)  gClipX1 = (INT32)gScreenWidth;
  gClipY1 = y + h; if (gClipY1 > (INT32)gScreenHeight) gClipY1 = (INT32)gScreenHeight;
  if (gClipX0 > gClipX1) gClipX0 = gClipX1;
  if (gClipY0 > gClipY1) gClipY0 = gClipY1;
}

STATIC VOID ResetClip(VOID) {
  gClipX0 = 0; gClipY0 = 0;
  gClipX1 = (INT32)gScreenWidth;
  gClipY1 = (INT32)gScreenHeight;
}

VOID DrawChar(CHAR16 ch, INT32 x, INT32 y, UINT32 color) {
  if (ch > 127) ch = '?';

  INT32 Scale = (INT32)gFontScale;
  if (Scale < 1) Scale = 1;
  if (Scale > 3) Scale = 3;

  CONST UINT8 *Glyph = FONT_8x8[ch];

  if (Scale == 1 &&
    x >= gClipX0 && y >= gClipY0 &&
    x + 8 <= gClipX1 && y + 8 <= gClipY1) {
    MarkDirtyRect(x, y, x + 8, y + 8);
  for (INT32 Row = 0; Row < 8; Row++) {
    UINT8 Bits = Glyph[Row];
    UINT32 *Dst = &gBackBuffer[(y + Row) * gPixelsPerScanLine + x];
    for (INT32 Col = 0; Col < 8; Col++) {
      if (Bits & (1U << (7 - Col)))
        Dst[Col] = color;
    }
  }
  return;
    }

    for (INT32 Row = 0; Row < 8; Row++) {
      UINT8 Bits = Glyph[Row];
      for (INT32 Col = 0; Col < 8; Col++) {
        if (!(Bits & (1U << (7 - Col))))
          continue;
        DrawRect(
          x + Col * Scale,
          y + Row * Scale,
          Scale,
          Scale,
          color
        );
      }
    }
}

VOID DrawString(IN CONST CHAR16 *str, INT32 x, INT32 y, UINT32 color) {
  INT32 cw = CharW();
  while (*str) { DrawChar(*str, x, y, color); x += cw; str++; }
}

VOID DrawButton(INT32 x, INT32 y, INT32 w, INT32 h, CONST CHAR16 *label, UINT32 bg, UINT32 fg) {
  DrawRect(x, y, w, h, bg);
  DrawString(label, x + (w - TextW(label)) / 2, y + (h - CharH()) / 2, fg);
}

STATIC VOID CalibrateTsc(VOID) {
  UINT64 c0 = read_tsc();
  gBS->Stall(5000000);
  UINT64 c1 = read_tsc();
  gTscPerUs = (c1 - c0) / 5000000;
  if (gTscPerUs == 0) gTscPerUs = 1000;
  gFpsWindowStart = read_tsc();
}

STATIC VOID FrameDelayTsc(UINT32 Us) {
  if (Us == 0) return;
  if (gTscPerUs == 0) { gBS->Stall(Us); return; }
  UINT64 end = read_tsc() + (UINT64)Us * gTscPerUs;
  while (read_tsc() < end) { }
}

STATIC VOID CopyTileRow(UINT32 *dst, CONST UINT32 *src, INT32 tw) {
  INT32 i = 0;
  while (i < tw && (((UINTN)(dst + i)) & 0xF) != 0) { dst[i] = src[i]; i++; }
  INT32 quads = (tw - i) >> 2;
  for (INT32 q = 0; q < quads; q++)
    _mm_stream_si128((__m128i *)(dst + i + q*4),
                     _mm_loadu_si128((CONST __m128i *)(src + i + q*4)));
    for (INT32 j = i + quads * 4; j < tw; j++) dst[j] = src[j];
}

VOID SwapBuffers(VOID) {
  if (gBackBuffer == gFrameBuffer) return;

  INT32 W = (INT32)gScreenWidth;
  INT32 H = (INT32)gScreenHeight;

  for (INT32 ty = 0; ty < MAX_TILES_Y; ty++) {
    INT32 tileY = ty << TILE_SHIFT;
    if (tileY >= H) break;
    INT32 th = TILE_SIZE;
    if (tileY + th > H) th = H - tileY;
    INT32 rowBits = ty * MAX_TILES_X;
    for (INT32 tx = 0; tx < MAX_TILES_X; tx++) {
      INT32 tileX = tx << TILE_SHIFT;
      if (tileX >= W) break;
      INT32 bit = rowBits + tx;
      if (!(gDirtyBits[bit >> 3] & (UINT8)(1u << (bit & 7)))) continue;
      INT32 tw = TILE_SIZE;
      if (tileX + tw > W) tw = W - tileX;
      for (INT32 r = 0; r < th; r++) {
        UINT32 *src = &gBackBuffer[(tileY + r) * gPixelsPerScanLine + tileX];
        UINT32 *dst = &gFrameBuffer[(tileY + r) * gPixelsPerScanLine + tileX];
        CopyTileRow(dst, src, tw);
      }
    }
  }

  _mm_sfence();
  gBS->SetMem(gDirtyBits, sizeof(gDirtyBits), 0);
}

/*
 * Discover a standard PCI HD Audio or AC'97 controller.
 * This selects a controller only; codec routing and PCM playback are
 * initialized by later backend code. HD Audio is preferred when present.
 */
STATIC EFI_STATUS DiscoverAudioController(VOID) {
  EFI_STATUS Status;
  EFI_HANDLE *Handles = NULL;
  UINTN HandleCount = 0;
  EFI_PCI_IO_PROTOCOL *HdaCandidate = NULL;
  EFI_HANDLE HdaHandle = NULL;
  UINT16 HdaVendor = 0, HdaDevice = 0;
  EFI_PCI_IO_PROTOCOL *Ac97Candidate = NULL;
  EFI_HANDLE Ac97Handle = NULL;
  UINT16 Ac97Vendor = 0, Ac97Device = 0;

  if (gAudioControllerKind != AudioControllerNone)
    return EFI_SUCCESS;

  Status = gBS->LocateHandleBuffer(
    ByProtocol, &gEfiPciIoProtocolGuid, NULL, &HandleCount, &Handles);
  if (EFI_ERROR(Status))
    return Status;

  for (UINTN Index = 0; Index < HandleCount; Index++) {
    EFI_PCI_IO_PROTOCOL *PciIo = NULL;
    UINT8 Config[4] = {0, 0, 0, 0};
    UINT8 ClassCode, SubClass;
    UINT16 VendorId, DeviceId;

    Status = gBS->HandleProtocol(
      Handles[Index], &gEfiPciIoProtocolGuid, (VOID **)&PciIo);
    if (EFI_ERROR(Status) || PciIo == NULL)
      continue;

    Status = PciIo->Pci.Read(
      PciIo, EfiPciIoWidthUint8, 0, sizeof(Config), Config);
    if (EFI_ERROR(Status))
      continue;

    VendorId = (UINT16)(Config[0] | ((UINT16)Config[1] << 8));
    DeviceId = (UINT16)(Config[2] | ((UINT16)Config[3] << 8));

    /* Read the class tuple: ProgIF, SubClass, BaseClass. */
    {
      UINT8 ClassTuple[3] = {0, 0, 0};
      Status = PciIo->Pci.Read(
        PciIo, EfiPciIoWidthUint8, 0x09, 3, ClassTuple);
      if (EFI_ERROR(Status))
        continue;
      SubClass = ClassTuple[1];
      ClassCode = ClassTuple[2];
    }

    if (ClassCode != 0x04)
      continue;

    if (SubClass == 0x03 && HdaCandidate == NULL) {
      HdaCandidate = PciIo;
      HdaHandle = Handles[Index];
      HdaVendor = VendorId;
      HdaDevice = DeviceId;
    } else if (SubClass == 0x01 && Ac97Candidate == NULL) {
      Ac97Candidate = PciIo;
      Ac97Handle = Handles[Index];
      Ac97Vendor = VendorId;
      Ac97Device = DeviceId;
    }
  }

  if (Handles != NULL)
    gBS->FreePool(Handles);

  if (HdaCandidate != NULL) {
    gAudioControllerKind = AudioControllerHda;
    gAudioPciIo = HdaCandidate;
    gAudioControllerHandle = HdaHandle;
    gAudioControllerVendorId = HdaVendor;
    gAudioControllerDeviceId = HdaDevice;
    return EFI_SUCCESS;
  }

  if (Ac97Candidate != NULL) {
    gAudioControllerKind = AudioControllerAc97;
    gAudioPciIo = Ac97Candidate;
    gAudioControllerHandle = Ac97Handle;
    gAudioControllerVendorId = Ac97Vendor;
    gAudioControllerDeviceId = Ac97Device;
    return EFI_SUCCESS;
  }

  return EFI_NOT_FOUND;
}

/*
 * Initialize the selected Intel HD Audio controller without starting PCM.
 * This enables MMIO, validates BAR0, resets the controller, and reads the
 * controller's codec-presence status. CORB/RIRB DMA and codec verbs are the
 * next stage, so bus mastering is intentionally not enabled here.
 */
#define HDA_REG_GCAP       0x00
#define HDA_REG_GCTL       0x08
#define HDA_REG_STATESTS   0x0E
#define HDA_GCTL_CRST      0x00000001U

STATIC EFI_STATUS SetHdaControllerResetState(BOOLEAN ReleaseReset) {
  EFI_STATUS Status;
  UINT32 Gctl = 0;

  Status = gAudioPciIo->Mem.Read(
    gAudioPciIo, EfiPciIoWidthUint32, 0, HDA_REG_GCTL, 1, &Gctl);
  if (EFI_ERROR(Status))
    return Status;

  if (ReleaseReset)
    Gctl |= HDA_GCTL_CRST;
  else
    Gctl &= ~HDA_GCTL_CRST;

  Status = gAudioPciIo->Mem.Write(
    gAudioPciIo, EfiPciIoWidthUint32, 0, HDA_REG_GCTL, 1, &Gctl);
  if (EFI_ERROR(Status))
    return Status;

  for (UINTN Attempt = 0; Attempt < 100; Attempt++) {
    Status = gAudioPciIo->Mem.Read(
      gAudioPciIo, EfiPciIoWidthUint32, 0, HDA_REG_GCTL, 1, &Gctl);
    if (EFI_ERROR(Status))
      return Status;

    if (((Gctl & HDA_GCTL_CRST) != 0) == (ReleaseReset != FALSE))
      return EFI_SUCCESS;

    gBS->Stall(1000);
  }

  return EFI_TIMEOUT;
}

STATIC EFI_STATUS InitializeHdaControllerInternal(VOID) {
  EFI_STATUS Status;
  UINT32 Bar0 = 0;
  UINT32 Bar0Upper = 0;
  UINT64 Bar0Base;
  UINT16 OldCodecMask = 0;
  UINT16 CodecMask = 0;
  UINT16 Gcap = 0;

  if (gAudioControllerKind != AudioControllerHda || gAudioPciIo == NULL)
    return EFI_UNSUPPORTED;

  /* Enable the controller's PCI memory-space decoder. */
  Status = gAudioPciIo->Attributes(
    gAudioPciIo,
    EfiPciIoAttributeOperationEnable,
    EFI_PCI_IO_ATTRIBUTE_MEMORY,
    NULL);
  if (EFI_ERROR(Status))
    return Status;

  /* HD Audio's standard controller-register window is BAR0. */
  Status = gAudioPciIo->Pci.Read(
    gAudioPciIo, EfiPciIoWidthUint32, 0x10, 1, &Bar0);
  if (EFI_ERROR(Status))
    return Status;
  if (Bar0 == 0 || Bar0 == 0xFFFFFFFFU || (Bar0 & 0x1U) != 0)
    return EFI_UNSUPPORTED;
  /* BAR type 3 is reserved; type 2 is the valid 64-bit memory form. */
  if ((Bar0 & 0x6U) == 0x6U)
    return EFI_UNSUPPORTED;

  Bar0Base = (UINT64)(Bar0 & ~0x0FU);
  if ((Bar0 & 0x6U) == 0x4U) {
    Status = gAudioPciIo->Pci.Read(
      gAudioPciIo, EfiPciIoWidthUint32, 0x14, 1, &Bar0Upper);
    if (EFI_ERROR(Status))
      return Status;
    Bar0Base |= ((UINT64)Bar0Upper << 32);
  }
  if (Bar0Base == 0)
    return EFI_NOT_READY;

  /* GCTL is the only controller register that may be touched during reset.
   *     First bring the link up so stale STATESTS bits can be cleared safely. */
  Status = SetHdaControllerResetState(TRUE);
  if (EFI_ERROR(Status))
    return Status;
  gBS->Stall(1000);

  Status = gAudioPciIo->Mem.Read(
    gAudioPciIo, EfiPciIoWidthUint16, 0, HDA_REG_STATESTS, 1, &OldCodecMask);
  if (EFI_ERROR(Status))
    return Status;
  OldCodecMask &= 0x7FFFU;
  if (OldCodecMask != 0) {
    /* STATESTS is write-one-to-clear; clear old events before re-enumerating. */
    Status = gAudioPciIo->Mem.Write(
      gAudioPciIo, EfiPciIoWidthUint16, 0,
      HDA_REG_STATESTS, 1, &OldCodecMask);
    if (EFI_ERROR(Status))
      return Status;
  }

  /* Force a fresh link reset, then wait for the controller to leave reset. */
  Status = SetHdaControllerResetState(FALSE);
  if (EFI_ERROR(Status))
    return Status;
  gBS->Stall(1000);
  Status = SetHdaControllerResetState(TRUE);
  if (EFI_ERROR(Status))
    return Status;

  /* 1 ms exceeds the HDA spec's 521 us codec-enumeration settling time. */
  gBS->Stall(1000);

  Status = gAudioPciIo->Mem.Read(
    gAudioPciIo, EfiPciIoWidthUint16, 0, HDA_REG_GCAP, 1, &Gcap);
  if (EFI_ERROR(Status))
    return Status;
  Status = gAudioPciIo->Mem.Read(
    gAudioPciIo, EfiPciIoWidthUint16, 0, HDA_REG_STATESTS, 1, &CodecMask);
  if (EFI_ERROR(Status))
    return Status;

  gHdaGlobalCapabilities = Gcap;
  gHdaCodecPresenceMask = (UINT16)(CodecMask & 0x7FFFU);
  return EFI_SUCCESS;
}

STATIC EFI_STATUS InitializeHdaController(VOID) {
  gHdaInitStatus = InitializeHdaControllerInternal();
  return gHdaInitStatus;
}

/* HDA Immediate Command Interface: no CORB/RIRB DMA is needed for ID reads. */
#define HDA_REG_IC        0x60
#define HDA_REG_IR        0x64
#define HDA_REG_ICS       0x68
#define HDA_REG_CORBCTL   0x4C
#define HDA_REG_RIRBCTL   0x5C
#define HDA_RING_RUN      0x02U
#define HDA_ICS_ICB       0x0001U
#define HDA_ICS_IRV       0x0002U
#define HDA_VERB_GET_PARAMETER 0x000F0000U

STATIC EFI_STATUS HdaSendImmediateCommandToNode(
  UINT8 CodecAddress, UINT8 NodeId, UINT32 Verb, UINT32 *Response) {
  EFI_STATUS Status;
  UINT16 Ics = 0;
  UINT8 CorbControl = 0;
  UINT8 RirbControl = 0;
  UINT16 ClearResponse = HDA_ICS_IRV;
  UINT16 StartCommand = HDA_ICS_ICB;
  UINT32 Command;
  UINT32 Result = 0;

  if (gAudioControllerKind != AudioControllerHda ||
    gAudioPciIo == NULL || Response == NULL ||
    CodecAddress > 0x0F || NodeId > 0x7F)
    return EFI_INVALID_PARAMETER;

  /* PIO immediate commands and CORB/RIRB DMA must never run together. */
  Status = gAudioPciIo->Mem.Read(
    gAudioPciIo, EfiPciIoWidthUint8, 0, HDA_REG_CORBCTL, 1, &CorbControl);
  if (EFI_ERROR(Status)) return Status;
  Status = gAudioPciIo->Mem.Read(
    gAudioPciIo, EfiPciIoWidthUint8, 0, HDA_REG_RIRBCTL, 1, &RirbControl);
  if (EFI_ERROR(Status)) return Status;
  if ((CorbControl & HDA_RING_RUN) != 0 ||
    (RirbControl & HDA_RING_RUN) != 0)
    return EFI_NOT_READY;

  for (UINTN Attempt = 0; Attempt < 100; Attempt++) {
    Status = gAudioPciIo->Mem.Read(
      gAudioPciIo, EfiPciIoWidthUint16, 0, HDA_REG_ICS, 1, &Ics);
    if (EFI_ERROR(Status)) return Status;
    if ((Ics & HDA_ICS_ICB) == 0) break;
    if (Attempt == 99) return EFI_TIMEOUT;
    gBS->Stall(1000);
  }

  /* Clear a previous response-valid flag before issuing the next command. */
  Status = gAudioPciIo->Mem.Write(
    gAudioPciIo, EfiPciIoWidthUint16, 0, HDA_REG_ICS, 1, &ClearResponse);
  if (EFI_ERROR(Status)) return Status;

  Command = ((UINT32)(CodecAddress & 0x0F) << 28) |
  ((UINT32)(NodeId & 0x7F) << 20) | Verb;
  Status = gAudioPciIo->Mem.Write(
    gAudioPciIo, EfiPciIoWidthUint32, 0, HDA_REG_IC, 1, &Command);
  if (EFI_ERROR(Status)) return Status;

  Status = gAudioPciIo->Mem.Write(
    gAudioPciIo, EfiPciIoWidthUint16, 0, HDA_REG_ICS, 1, &StartCommand);
  if (EFI_ERROR(Status)) return Status;

  for (UINTN Attempt = 0; Attempt < 100; Attempt++) {
    Status = gAudioPciIo->Mem.Read(
      gAudioPciIo, EfiPciIoWidthUint16, 0, HDA_REG_ICS, 1, &Ics);
    if (EFI_ERROR(Status)) return Status;

    if ((Ics & HDA_ICS_ICB) == 0 && (Ics & HDA_ICS_IRV) != 0) {
      Status = gAudioPciIo->Mem.Read(
        gAudioPciIo, EfiPciIoWidthUint32, 0, HDA_REG_IR, 1, &Result);
      if (EFI_ERROR(Status)) return Status;
      *Response = Result;
      return EFI_SUCCESS;
    }

    if (Attempt == 99) return EFI_TIMEOUT;
    gBS->Stall(1000);
  }

  return EFI_TIMEOUT;
  }

  STATIC EFI_STATUS HdaSendImmediateCommand(
    UINT8 CodecAddress, UINT32 Verb, UINT32 *Response) {
    return HdaSendImmediateCommandToNode(CodecAddress, 0, Verb, Response);
    }

    STATIC EFI_STATUS QueryHdaCodec(VOID) {
      EFI_STATUS Status = EFI_NOT_FOUND;
      UINT32 CodecId = 0;
      UINT32 Revision = 0;

      gHdaCodecQueryStatus = EFI_NOT_FOUND;
      gHdaCodecAddress = 0xFF;
      gHdaCodecId = 0;
      gHdaCodecRevision = 0;

      if (EFI_ERROR(gHdaInitStatus)) {
        gHdaCodecQueryStatus = gHdaInitStatus;
        return gHdaCodecQueryStatus;
      }
      if (gHdaCodecPresenceMask == 0)
        return gHdaCodecQueryStatus;

      /* STATESTS bit N reports the codec responding at address N. */
      for (UINT8 Address = 0; Address < 15; Address++) {
        if ((gHdaCodecPresenceMask & (1U << Address)) == 0)
          continue;

        Status = HdaSendImmediateCommand(
          Address, HDA_VERB_GET_PARAMETER, &CodecId);
        if (EFI_ERROR(Status))
          continue;
        if (CodecId == 0 || CodecId == 0xFFFFFFFFU) {
          Status = EFI_DEVICE_ERROR;
          continue;
        }

        gHdaCodecAddress = Address;
        gHdaCodecId = CodecId;

        /* Parameter 0x02 returns the codec revision ID. */
        if (!EFI_ERROR(HdaSendImmediateCommand(
          Address, HDA_VERB_GET_PARAMETER | 0x02U, &Revision)))
          gHdaCodecRevision = Revision;

        gHdaCodecQueryStatus = EFI_SUCCESS;
        return EFI_SUCCESS;
      }

      gHdaCodecQueryStatus = Status;
      return Status;
    }

    /* Standard HDA codec parameters and verbs used for read-only topology discovery. */
    #define HDA_PARAM_SUBORDINATE_NODE_COUNT  0x04U
    #define HDA_PARAM_FUNCTION_GROUP_TYPE    0x05U
    #define HDA_PARAM_WIDGET_CAPABILITIES    0x09U
    #define HDA_PARAM_PIN_CAPABILITIES       0x0CU
    #define HDA_PARAM_CONNECTION_LIST_LENGTH 0x0EU
    #define HDA_VERB_GET_CONNECTION_LIST_ENTRY 0x000F0200U
    #define HDA_FUNCTION_GROUP_AUDIO         0x01U
    #define HDA_WIDGET_TYPE_PIN_COMPLEX      0x04U
    #define HDA_PIN_CAP_OUTPUT                (1U << 4)
    #define HDA_PIN_CAP_EAPD                  (1U << 16)
    #define HDA_PIN_DEFAULT_DEVICE_SPEAKER    0x01U
    #define HDA_VERB_GET_CONFIG_DEFAULT       0x000F1C00U

    STATIC EFI_STATUS HdaGetParameterAtNode(
      UINT8 NodeId, UINT8 ParameterId, UINT32 *Response) {
      return HdaSendImmediateCommandToNode(
        gHdaCodecAddress, NodeId,
        HDA_VERB_GET_PARAMETER | (UINT32)ParameterId, Response);
      }

      STATIC EFI_STATUS HdaGetConnectionListEntry(
        UINT8 WidgetNid,
        UINT8 EntryIndex,
        BOOLEAN LongForm,
        UINT16 *ConnectionNid,
        BOOLEAN *IsRange,
        UINT16 *RawEntry
      )
      {
        EFI_STATUS Status;
        UINT32 Response = 0;
        UINT16 Entry;
        UINT8 EntriesPerResponse;
        UINT8 ResponseIndex;
        UINT8 Slot;

        if (ConnectionNid == NULL || IsRange == NULL || RawEntry == NULL)
          return EFI_INVALID_PARAMETER;

        EntriesPerResponse = LongForm ? 2U : 4U;
        ResponseIndex = (UINT8)(
          EntryIndex - (EntryIndex % EntriesPerResponse));
        Slot = (UINT8)(EntryIndex - ResponseIndex);

        Status = HdaSendImmediateCommandToNode(
          gHdaCodecAddress,
          WidgetNid,
          HDA_VERB_GET_CONNECTION_LIST_ENTRY | ResponseIndex,
          &Response
        );
        if (EFI_ERROR(Status))
          return Status;

        if (LongForm)
          Entry = (UINT16)((Response >> (Slot * 16U)) & 0xFFFFU);
        else
          Entry = (UINT16)((Response >> (Slot * 8U)) & 0x00FFU);

        *IsRange = LongForm
        ? (BOOLEAN)((Entry & 0x8000U) != 0)
        : (BOOLEAN)((Entry & 0x0080U) != 0);

        *ConnectionNid = LongForm
        ? (UINT16)(Entry & 0x7FFFU)
        : (UINT16)(Entry & 0x007FU);

        *RawEntry = Entry;

        return (*ConnectionNid != 0) ? EFI_SUCCESS : EFI_NOT_FOUND;
      }


      /*
       * Enumerate the codec's audio function group and locate a pin whose default
       * configuration identifies it as a speaker and whose pin caps allow output.
       * This stage only reads standard codec parameters; it does not route audio,
       * change pin controls, enable an amplifier, or start DMA playback.
       */
      STATIC EFI_STATUS DiscoverHdaSpeakerPin(VOID) {
        EFI_STATUS Status;
        UINT32 NodeCountInfo = 0;
        UINT32 FunctionGroupType = 0;
        UINT32 WidgetCaps = 0;
        UINT32 PinCaps = 0;
        UINT32 PinConfig = 0;
        UINT32 ConnectionInfo = 0;
        UINT8 FirstFunctionGroup;
        UINT8 FunctionGroupCount;

        gHdaSpeakerScanStatus = EFI_NOT_FOUND;
        gHdaAudioFunctionGroupNid = 0xFF;
        gHdaSpeakerPinNid = 0xFF;
        gHdaSpeakerPinConfig = 0;
        gHdaSpeakerPinCaps = 0;
        gHdaSpeakerPinConnectionCount = 0;
        gHdaSpeakerConnectionStatus = EFI_NOT_READY;
        gHdaSpeakerConnectionNid = 0xFFFF;
        gHdaSpeakerConnectionRaw = 0;
        gHdaSpeakerConnectionLongForm = FALSE;
        gHdaSpeakerConnectionIsRange = FALSE;
        gHdaSpeakerConnectedWidgetStatus = EFI_NOT_READY;
        gHdaSpeakerConnectedWidgetCaps = 0;
        gHdaSpeakerConnectedWidgetType = 0xFF;

        if (gHdaCodecQueryStatus != EFI_SUCCESS || gHdaCodecAddress > 0x0F) {
          gHdaSpeakerScanStatus = EFI_NOT_READY;
          return gHdaSpeakerScanStatus;
        }

        /* Root NID 0 reports the starting NID and count of function groups. */
        Status = HdaGetParameterAtNode(
          0, HDA_PARAM_SUBORDINATE_NODE_COUNT, &NodeCountInfo);
        if (EFI_ERROR(Status)) {
          gHdaSpeakerScanStatus = Status;
          return Status;
        }
        FirstFunctionGroup = (UINT8)((NodeCountInfo >> 16) & 0xFFU);
        FunctionGroupCount = (UINT8)(NodeCountInfo & 0xFFU);
        if (FunctionGroupCount == 0) {
          gHdaSpeakerScanStatus = EFI_NOT_FOUND;
          return gHdaSpeakerScanStatus;
        }
        if (FunctionGroupCount > 32)
          FunctionGroupCount = 32;

        for (UINTN GroupIndex = 0; GroupIndex < FunctionGroupCount; GroupIndex++) {
          UINTN GroupNumber = (UINTN)FirstFunctionGroup + GroupIndex;
          UINT8 GroupNid;
          UINT8 FirstWidget;
          UINT8 WidgetCount;

          if (GroupNumber > 0x7F)
            break;
          GroupNid = (UINT8)GroupNumber;

          Status = HdaGetParameterAtNode(
            GroupNid, HDA_PARAM_FUNCTION_GROUP_TYPE, &FunctionGroupType);
          if (EFI_ERROR(Status) ||
            (FunctionGroupType & 0xFFU) != HDA_FUNCTION_GROUP_AUDIO)
            continue;

          gHdaAudioFunctionGroupNid = GroupNid;
          Status = HdaGetParameterAtNode(
            GroupNid, HDA_PARAM_SUBORDINATE_NODE_COUNT, &NodeCountInfo);
          if (EFI_ERROR(Status))
            continue;

          FirstWidget = (UINT8)((NodeCountInfo >> 16) & 0xFFU);
          WidgetCount = (UINT8)(NodeCountInfo & 0xFFU);
          if (WidgetCount > 96)
            WidgetCount = 96;

          for (UINTN WidgetIndex = 0; WidgetIndex < WidgetCount; WidgetIndex++) {
            UINTN WidgetNumber = (UINTN)FirstWidget + WidgetIndex;
            UINT8 WidgetNid;
            UINT8 WidgetType;
            UINT8 DefaultDevice;

            if (WidgetNumber > 0x7F)
              break;
            WidgetNid = (UINT8)WidgetNumber;

            Status = HdaGetParameterAtNode(
              WidgetNid, HDA_PARAM_WIDGET_CAPABILITIES, &WidgetCaps);
            if (EFI_ERROR(Status))
              continue;
            WidgetType = (UINT8)((WidgetCaps >> 20) & 0x0FU);
            if (WidgetType != HDA_WIDGET_TYPE_PIN_COMPLEX)
              continue;

            Status = HdaGetParameterAtNode(
              WidgetNid, HDA_PARAM_PIN_CAPABILITIES, &PinCaps);
            if (EFI_ERROR(Status) || (PinCaps & HDA_PIN_CAP_OUTPUT) == 0)
              continue;

            Status = HdaSendImmediateCommandToNode(
              gHdaCodecAddress, WidgetNid,
              HDA_VERB_GET_CONFIG_DEFAULT, &PinConfig);
            if (EFI_ERROR(Status) || PinConfig == 0 || PinConfig == 0xFFFFFFFFU)
              continue;

            DefaultDevice = (UINT8)((PinConfig >> 20) & 0x0FU);
            if (DefaultDevice != HDA_PIN_DEFAULT_DEVICE_SPEAKER)
              continue;

            gHdaSpeakerPinNid = WidgetNid;
            gHdaSpeakerPinConfig = PinConfig;
            gHdaSpeakerPinCaps = PinCaps;

            /* Read the connection-list format and entry count. */
            Status = HdaGetParameterAtNode(
              WidgetNid, HDA_PARAM_CONNECTION_LIST_LENGTH, &ConnectionInfo);
            if (EFI_ERROR(Status)) {
              gHdaSpeakerConnectionStatus = Status;
            } else {
              gHdaSpeakerPinConnectionCount = (UINT8)(ConnectionInfo & 0x7FU);
              gHdaSpeakerConnectionLongForm =
              (BOOLEAN)((ConnectionInfo & 0x80U) != 0);

              if (gHdaSpeakerPinConnectionCount == 0) {
                gHdaSpeakerConnectionStatus = EFI_NOT_FOUND;
              } else {

                Status = HdaGetConnectionListEntry(
                  WidgetNid,
                  0,
                  gHdaSpeakerConnectionLongForm,
                  &gHdaSpeakerConnectionNid,
                  &gHdaSpeakerConnectionIsRange,
                  &gHdaSpeakerConnectionRaw
                );

                gHdaSpeakerConnectionStatus = Status;

                if (EFI_ERROR(Status)) {
                  gHdaSpeakerConnectedWidgetStatus = Status;
                } else {
                  if (gHdaSpeakerConnectionNid > 0x7FU) {
                    gHdaSpeakerConnectedWidgetStatus = EFI_UNSUPPORTED;
                  } else {
                    Status = HdaGetParameterAtNode(
                      (UINT8)gHdaSpeakerConnectionNid,
                                                   HDA_PARAM_WIDGET_CAPABILITIES,
                                                   &gHdaSpeakerConnectedWidgetCaps
                    );

                    gHdaSpeakerConnectedWidgetStatus = Status;

                    if (!EFI_ERROR(Status)) {
                      gHdaSpeakerConnectedWidgetType =
                      (UINT8)((gHdaSpeakerConnectedWidgetCaps >> 20) & 0x0FU);
                    }
                  }
                }
              }
            }

            gHdaSpeakerScanStatus = EFI_SUCCESS;
            return EFI_SUCCESS;
          }
        }

        return gHdaSpeakerScanStatus;
      }

      /*
       * Minimal Intel HD Audio PCM test output.
       * Uses a two-entry, 128-byte-aligned BDL and a PCI common DMA buffer.
       * The codec path is configured only for the short test tone; the stream is
       * stopped and its DMA resources are released before returning.
       */
      #define HDA_PARAM_PCM_RATES                 0x0AU
      #define HDA_PARAM_STREAM_FORMATS            0x0BU
      #define HDA_PARAM_OUTPUT_AMP_CAPABILITIES   0x12U
      #define HDA_VERB_SET_STREAM_FORMAT          0x00020000U
      #define HDA_VERB_SET_AMP_GAIN_MUTE          0x00030000U
      #define HDA_VERB_SET_POWER_STATE            0x00070500U
      #define HDA_VERB_SET_CHANNEL_STREAM_ID      0x00070600U
      #define HDA_VERB_SET_PIN_WIDGET_CONTROL     0x00070700U
      #define HDA_VERB_SET_EAPD_BTL_ENABLE        0x00070C00U
      #define HDA_VERB_GET_PIN_WIDGET_CONTROL     0x000F0700U
      #define HDA_VERB_GET_EAPD_BTL_ENABLE        0x000F0C00U
      #define HDA_HDA_STREAM_BASE                 0x80U
      #define HDA_STREAM_STRIDE                   0x20U
      #define HDA_STREAM_CTL                      0x00U
      #define HDA_STREAM_STS                      0x03U
      #define HDA_STREAM_LPIB                     0x04U
      #define HDA_STREAM_CBL                      0x08U
      #define HDA_STREAM_LVI                      0x0CU
      #define HDA_STREAM_FMT                      0x12U
      #define HDA_STREAM_BDPL                     0x18U
      #define HDA_STREAM_BDPU                     0x1CU
      #define HDA_STREAM_CTL_SRST                 0x01U
      #define HDA_STREAM_CTL_RUN                  0x02U
      #define HDA_STREAM_STS_BCIS                 0x04U
      #define HDA_STREAM_STS_FIFOE                0x08U
      #define HDA_STREAM_STS_DESE                 0x10U
      #define HDA_STREAM_STS_CLEAR                0x1CU
      #define HDA_PCM_RATE_48000                  (1U << 6)
      #define HDA_PCM_SIZE_16BIT                 (1U << 17)
      #define HDA_PCM_FORMAT_PCM                 (1U << 0)
      #define HDA_PCM_STREAM_FORMAT_48K_16_STEREO 0x0011U
      #define HDA_PCM_TEST_RATE                   48000U
      #define HDA_PCM_TONE_AMPLITUDE             30000
      #define HDA_PCM_TEST_FREQUENCY              600U
      #define HDA_PCM_TEST_DURATION_MS            20U
      #define HDA_PCM_TEST_FRAMES                 144000U
      #define HDA_PCM_TEST_BYTES                  (HDA_PCM_TEST_FRAMES * 4U)
      #define HDA_PCM_TEST_HALF_BYTES             (HDA_PCM_TEST_BYTES / 2U)
      #define HDA_DMA_BDL_REGION_BYTES            EFI_PAGE_SIZE
      #define HDA_DMA_PCM_OFFSET                  EFI_PAGE_SIZE
      #define HDA_DMA_PAGE_COUNT                  142U
      #define HDA_DMA_ALLOCATION_BYTES            (HDA_DMA_PAGE_COUNT * EFI_PAGE_SIZE)
      #define HDA_PCM_TEST_STREAM_TAG             1U

      #pragma pack(push, 1)
      typedef struct {
        EFI_PHYSICAL_ADDRESS Address;
        UINT32 Length;
        UINT32 Flags;
      } HDA_PCM_BDLE;
      #pragma pack(pop)

      STATIC EFI_STATUS HdaWriteCodecVerb(
        UINT8 NodeId, UINT32 Verb, UINT32 Payload) {
        UINT32 Response = 0;
        return HdaSendImmediateCommandToNode(
          gHdaCodecAddress, NodeId, Verb | Payload, &Response);
        }

        #define HDA_DEFAULT_OUTPUT_VOLUME_PERCENT 80U

        STATIC EFI_STATUS HdaSetOutputAmpVolume(
          UINT8 NodeId, UINT32 AmpCaps) {
          UINT32 StepCount;
          UINT32 GainIndex;
          UINT32 Payload;

          /* A zero/all-ones response means this widget has no usable output amp. */
          if (AmpCaps == 0 || AmpCaps == 0xFFFFFFFFU)
            return EFI_SUCCESS;

          /* HDA amp capabilities bits 14:8 report the number of gain steps. */
          StepCount = (AmpCaps >> 8) & 0x7FU;
          /* Map the requested default level to 80% of this widget's gain range. */
          GainIndex = (StepCount * HDA_DEFAULT_OUTPUT_VOLUME_PERCENT + 50U) / 100U;
          if (GainIndex > StepCount)
            GainIndex = StepCount;

          /* Output amp, left + right channels, unmuted; gain index in bits 6:0. */
          Payload = 0xB000U | (GainIndex & 0x7FU);
          return HdaWriteCodecVerb(
            NodeId, HDA_VERB_SET_AMP_GAIN_MUTE, Payload);
          }

          STATIC EFI_STATUS HdaResetOutputStream(UINT32 StreamOffset) {
            EFI_STATUS Status;
            UINT8 Control = HDA_STREAM_CTL_SRST;

            Status = gAudioPciIo->Mem.Write(
              gAudioPciIo, EfiPciIoWidthUint8, 0,
              StreamOffset + HDA_STREAM_CTL, 1, &Control);
            if (EFI_ERROR(Status))
              return Status;

            for (UINTN Attempt = 0; Attempt < 100; Attempt++) {
              Status = gAudioPciIo->Mem.Read(
                gAudioPciIo, EfiPciIoWidthUint8, 0,
                StreamOffset + HDA_STREAM_CTL, 1, &Control);
              if (EFI_ERROR(Status))
                return Status;
              if ((Control & HDA_STREAM_CTL_SRST) != 0)
                break;
              if (Attempt == 99)
                return EFI_TIMEOUT;
              gBS->Stall(1000);
            }

            Control = 0;
            Status = gAudioPciIo->Mem.Write(
              gAudioPciIo, EfiPciIoWidthUint8, 0,
              StreamOffset + HDA_STREAM_CTL, 1, &Control);
            if (EFI_ERROR(Status))
              return Status;

            for (UINTN Attempt = 0; Attempt < 100; Attempt++) {
              Status = gAudioPciIo->Mem.Read(
                gAudioPciIo, EfiPciIoWidthUint8, 0,
                StreamOffset + HDA_STREAM_CTL, 1, &Control);
              if (EFI_ERROR(Status))
                return Status;
              if ((Control & HDA_STREAM_CTL_SRST) == 0) {
                UINT8 ControlByte2 = 0;
                /* A stopped stream must also release its stream-number tag.
                 * Otherwise HdaFindFreeOutputStream treats the descriptor as busy,
                 * so the early boot test can prevent later startup sounds.
                 */
                Status = gAudioPciIo->Mem.Read(
                  gAudioPciIo, EfiPciIoWidthUint8, 0,
                  StreamOffset + HDA_STREAM_CTL + 2U, 1, &ControlByte2);
                if (EFI_ERROR(Status))
                  return Status;
                ControlByte2 &= 0x0FU;
                Status = gAudioPciIo->Mem.Write(
                  gAudioPciIo, EfiPciIoWidthUint8, 0,
                  StreamOffset + HDA_STREAM_CTL + 2U, 1, &ControlByte2);
                return Status;
              }
              gBS->Stall(1000);
            }

            return EFI_TIMEOUT;
          }

          STATIC EFI_STATUS HdaFindFreeOutputStream(UINT32 *StreamOffset, UINT8 *Control2) {
            UINT32 OutputCount;
            UINT32 InputCount;
            UINT32 Base;
            EFI_STATUS Status;

            if (StreamOffset == NULL || Control2 == NULL)
              return EFI_INVALID_PARAMETER;

            /* GCAP: OSS[15:12], ISS[11:8], BSS[7:3], 64-bit DMA support bit 0. */
            OutputCount = (gHdaGlobalCapabilities >> 12) & 0x0FU;
            InputCount = (gHdaGlobalCapabilities >> 8) & 0x0FU;
            if (OutputCount == 0 || InputCount > 15)
              return EFI_UNSUPPORTED;

            Base = HDA_HDA_STREAM_BASE + InputCount * HDA_STREAM_STRIDE;
            for (UINT32 Index = 0; Index < OutputCount; Index++) {
              UINT32 Offset = Base + Index * HDA_STREAM_STRIDE;
              UINT8 Control0 = 0;
              UINT8 ControlByte2 = 0;

              Status = gAudioPciIo->Mem.Read(
                gAudioPciIo, EfiPciIoWidthUint8, 0,
                Offset + HDA_STREAM_CTL, 1, &Control0);
              if (EFI_ERROR(Status))
                return Status;
              Status = gAudioPciIo->Mem.Read(
                gAudioPciIo, EfiPciIoWidthUint8, 0,
                Offset + HDA_STREAM_CTL + 2U, 1, &ControlByte2);
              if (EFI_ERROR(Status))
                return Status;

              if ((Control0 & (HDA_STREAM_CTL_RUN | HDA_STREAM_CTL_SRST)) == 0 &&
                (ControlByte2 & 0xF0U) == 0) {
                *StreamOffset = Offset;
              *Control2 = ControlByte2;
              return EFI_SUCCESS;
                }
            }

            return EFI_NOT_READY;
          }

          STATIC EFI_STATUS HdaRunSpeakerPcmTone(
            UINT32 FrequencyHz, UINT32 DurationMs, BOOLEAN UpdateBootStatus) {
            EFI_STATUS Status = EFI_NOT_READY;
            EFI_STATUS CleanupStatus;
            UINT32 DacNid = 0xFFU;
            UINT32 PcmRateCaps = 0;
            UINT32 PcmFormatCaps = 0;
            UINT32 DacAmpCaps = 0;
            UINT32 PinAmpCaps = 0;
            UINT32 DacWidgetCaps = 0;
            UINT32 PreviousPinControl = 0;
            UINT32 PreviousEapd = 0;
            UINT32 StreamOffset = 0;
            UINT32 Lpib = 0;
            UINT64 FrameCount64;
            UINT64 PcmBytes64;
            UINT64 PaddedBytes64;
            UINTN FrameCount = 0;
            UINTN PaddedPcmBytes = 0;
            UINTN HalfBytes = 0;
            UINTN DmaPageCount = 0;
            UINTN DmaAllocationBytes = 0;
            UINT32 PhaseAccumulator = 0;
            UINT8 StreamControl2 = 0;
            UINT8 StreamControl0 = 0;
            UINT8 StreamStatus = 0;
            UINT64 PreviousPciAttributes = 0;
            BOOLEAN HavePreviousPciAttributes = FALSE;
            BOOLEAN BusMasterWasEnabled = FALSE;
            BOOLEAN BusMasterEnabled = FALSE;
            BOOLEAN HavePreviousPinControl = FALSE;
            BOOLEAN HavePreviousEapd = FALSE;
            BOOLEAN PinControlChanged = FALSE;
            BOOLEAN EapdChanged = FALSE;
            BOOLEAN ConverterStreamAssigned = FALSE;
            BOOLEAN StreamResetDone = FALSE;
            BOOLEAN StreamRunning = FALSE;
            BOOLEAN DmaAllocated = FALSE;
            BOOLEAN DmaMapped = FALSE;
            BOOLEAN DmaSafeToFree = TRUE;
            VOID *DmaHostAddress = NULL;
            VOID *DmaMapping = NULL;
            EFI_PHYSICAL_ADDRESS DmaDeviceAddress = 0;
            UINTN MapBytes = 0;
            HDA_PCM_BDLE *Bdl;
            UINT8 *DmaBytes;
            INT16 *PcmSamples;

            if (UpdateBootStatus) {
              gHdaPcmTestStatus = EFI_NOT_READY;
              gHdaPcmTestPosition = 0;
              gHdaPcmTestStreamOffset = 0;
            }

            if (FrequencyHz == 0 || FrequencyHz >= (HDA_PCM_TEST_RATE / 2U) ||
              DurationMs == 0 || DurationMs > 10000U) {
              Status = EFI_INVALID_PARAMETER;
            goto Cleanup;
              }

              FrameCount64 = ((UINT64)HDA_PCM_TEST_RATE * DurationMs + 999U) / 1000U;
              PcmBytes64 = FrameCount64 * 4ULL;
              PaddedBytes64 = (PcmBytes64 + 255ULL) & ~255ULL;
              if (FrameCount64 == 0 || FrameCount64 > (UINT64)(~(UINTN)0) ||
                PcmBytes64 > 0xFFFFFF00ULL || PaddedBytes64 == 0 ||
                PaddedBytes64 > 0xFFFFFF00ULL ||
                PaddedBytes64 > (UINT64)(~(UINTN)0) - EFI_PAGE_SIZE) {
                Status = EFI_BAD_BUFFER_SIZE;
              goto Cleanup;
                }
                FrameCount = (UINTN)FrameCount64;
                PaddedPcmBytes = (UINTN)PaddedBytes64;
                HalfBytes = PaddedPcmBytes / 2U;
                if (HalfBytes == 0 || (HalfBytes & 0x7FU) != 0) {
                  Status = EFI_BAD_BUFFER_SIZE;
                  goto Cleanup;
                }
                DmaPageCount = EFI_SIZE_TO_PAGES(EFI_PAGE_SIZE + PaddedPcmBytes);
                if (DmaPageCount < 2U || DmaPageCount > 0x10000U ||
                  DmaPageCount > (~(UINTN)0) / EFI_PAGE_SIZE) {
                  Status = EFI_BAD_BUFFER_SIZE;
                goto Cleanup;
                  }
                  DmaAllocationBytes = DmaPageCount * EFI_PAGE_SIZE;
                  MapBytes = DmaAllocationBytes;

                  if (gAudioControllerKind != AudioControllerHda ||
                    gHdaInitStatus != EFI_SUCCESS ||
                    gHdaCodecQueryStatus != EFI_SUCCESS ||
                    gHdaSpeakerScanStatus != EFI_SUCCESS ||
                    gHdaSpeakerConnectionStatus != EFI_SUCCESS ||
                    gHdaSpeakerPinNid == 0xFF ||
                    gHdaSpeakerConnectionNid > 0x7FU ||
                    gHdaSpeakerConnectionIsRange ||
                    gHdaSpeakerConnectedWidgetStatus != EFI_SUCCESS ||
                    gHdaSpeakerConnectedWidgetType != 0x00U) {
                    Status = EFI_UNSUPPORTED;
                  goto Cleanup;
                    }

                    DacNid = gHdaSpeakerConnectionNid;
                    if ((gHdaSpeakerPinCaps & HDA_PIN_CAP_OUTPUT) == 0)
                    { Status = EFI_UNSUPPORTED; goto Cleanup; }

                    Status = HdaGetParameterAtNode(
                      (UINT8)DacNid, HDA_PARAM_WIDGET_CAPABILITIES, &DacWidgetCaps);
                    if (EFI_ERROR(Status))
                      goto Cleanup;
            if (((DacWidgetCaps >> 20) & 0x0FU) != 0x00U ||
              (DacWidgetCaps & 0x01U) == 0) {
              Status = EFI_UNSUPPORTED;
            goto Cleanup;
              }

              Status = HdaGetParameterAtNode(
                (UINT8)DacNid, HDA_PARAM_PCM_RATES, &PcmRateCaps);
              if (EFI_ERROR(Status))
                goto Cleanup;
            Status = HdaGetParameterAtNode(
              (UINT8)DacNid, HDA_PARAM_STREAM_FORMATS, &PcmFormatCaps);
            if (EFI_ERROR(Status))
              goto Cleanup;
            if ((PcmRateCaps & HDA_PCM_RATE_48000) == 0 ||
              (PcmRateCaps & HDA_PCM_SIZE_16BIT) == 0 ||
              (PcmFormatCaps & HDA_PCM_FORMAT_PCM) == 0) {
              Status = EFI_UNSUPPORTED;
            goto Cleanup;
              }

              /* The output amp is optional on each widget; query before attempting a set. */
              Status = HdaGetParameterAtNode(
                (UINT8)DacNid, HDA_PARAM_OUTPUT_AMP_CAPABILITIES, &DacAmpCaps);
              if (EFI_ERROR(Status))
                goto Cleanup;
            Status = HdaGetParameterAtNode(
              gHdaSpeakerPinNid, HDA_PARAM_OUTPUT_AMP_CAPABILITIES, &PinAmpCaps);
            if (EFI_ERROR(Status))
              goto Cleanup;

            /* Save the pin's existing enable states so the short test is reversible. */
            Status = HdaSendImmediateCommandToNode(
              gHdaCodecAddress, gHdaSpeakerPinNid,
              HDA_VERB_GET_PIN_WIDGET_CONTROL, &PreviousPinControl);
            if (!EFI_ERROR(Status))
              HavePreviousPinControl = TRUE;
            else
              goto Cleanup;
            Status = HdaSendImmediateCommandToNode(
              gHdaCodecAddress, gHdaSpeakerPinNid,
              HDA_VERB_GET_EAPD_BTL_ENABLE, &PreviousEapd);
            if (!EFI_ERROR(Status))
              HavePreviousEapd = TRUE;
            else
              goto Cleanup;

            Status = HdaFindFreeOutputStream(&StreamOffset, &StreamControl2);
            if (EFI_ERROR(Status))
              goto Cleanup;
            if (UpdateBootStatus)
              gHdaPcmTestStreamOffset = StreamOffset;

            /* Make the three nodes in the confirmed route available in D0. */
            Status = HdaWriteCodecVerb(
              gHdaAudioFunctionGroupNid, HDA_VERB_SET_POWER_STATE, 0);
            if (EFI_ERROR(Status)) goto Cleanup;
            Status = HdaWriteCodecVerb(
              (UINT8)DacNid, HDA_VERB_SET_POWER_STATE, 0);
            if (EFI_ERROR(Status)) goto Cleanup;
            Status = HdaWriteCodecVerb(
              gHdaSpeakerPinNid, HDA_VERB_SET_POWER_STATE, 0);
            if (EFI_ERROR(Status)) goto Cleanup;
            gBS->Stall(10000);

            /* Allocate one BDL page plus enough pages for this tone buffer. */
            Status = gAudioPciIo->AllocateBuffer(
              gAudioPciIo, AllocateAnyPages, EfiBootServicesData,
              DmaPageCount, &DmaHostAddress, 0);
            if (EFI_ERROR(Status) || DmaHostAddress == NULL) {
              if (!EFI_ERROR(Status)) Status = EFI_OUT_OF_RESOURCES;
              goto Cleanup;
            }
            DmaAllocated = TRUE;
            gBS->SetMem(DmaHostAddress, DmaAllocationBytes, 0);

            Status = gAudioPciIo->Map(
              gAudioPciIo, EfiPciIoOperationBusMasterCommonBuffer,
              DmaHostAddress, &MapBytes, &DmaDeviceAddress, &DmaMapping);
            if (EFI_ERROR(Status))
              goto Cleanup;
            DmaMapped = TRUE;
            if (MapBytes < DmaAllocationBytes || DmaDeviceAddress == 0 ||
              (DmaDeviceAddress & 0x7FU) != 0) {
              Status = EFI_DEVICE_ERROR;
            goto Cleanup;
              }
              if ((gHdaGlobalCapabilities & 0x0001U) == 0 &&
                (DmaDeviceAddress + DmaAllocationBytes - 1U) > 0xFFFFFFFFULL) {
                Status = EFI_UNSUPPORTED;
              goto Cleanup;
                }

                DmaBytes = (UINT8 *)DmaHostAddress;
                Bdl = (HDA_PCM_BDLE *)DmaHostAddress;
                PcmSamples = (INT16 *)(DmaBytes + HDA_DMA_PCM_OFFSET);
                for (UINTN Frame = 0; Frame < FrameCount; Frame++) {
                  INT16 Sample;
                  PhaseAccumulator += FrequencyHz;
                  if (PhaseAccumulator >= HDA_PCM_TEST_RATE)
                    PhaseAccumulator -= HDA_PCM_TEST_RATE;
                  /* Match the original PIT square-wave character, but use strong PCM levels. */
                  Sample = (PhaseAccumulator < (HDA_PCM_TEST_RATE / 2U)) ?
                  (INT16)HDA_PCM_TONE_AMPLITUDE :
                  (INT16)-HDA_PCM_TONE_AMPLITUDE;
                  PcmSamples[Frame * 2U] = Sample;
                  PcmSamples[Frame * 2U + 1U] = Sample;
                }

                /* HDA requires at least two BDL entries; each buffer starts on 128 bytes. */
                Bdl[0].Address = DmaDeviceAddress + HDA_DMA_PCM_OFFSET;
                Bdl[0].Length = HalfBytes;
                Bdl[0].Flags = 0;
                Bdl[1].Address = DmaDeviceAddress + HDA_DMA_PCM_OFFSET + HalfBytes;
                Bdl[1].Length = HalfBytes;
                Bdl[1].Flags = 1U; /* IOC on completion of the second half. */
                _mm_sfence();

                /* Enable PCI bus mastering only after the common DMA buffer is mapped. */
                Status = gAudioPciIo->Attributes(
                  gAudioPciIo, EfiPciIoAttributeOperationGet, 0, &PreviousPciAttributes);
                if (!EFI_ERROR(Status)) {
                  HavePreviousPciAttributes = TRUE;
                  BusMasterWasEnabled =
                  (BOOLEAN)((PreviousPciAttributes & EFI_PCI_IO_ATTRIBUTE_BUS_MASTER) != 0);
                }
                Status = gAudioPciIo->Attributes(
                  gAudioPciIo, EfiPciIoAttributeOperationEnable,
                  EFI_PCI_IO_ATTRIBUTE_BUS_MASTER, NULL);
                if (EFI_ERROR(Status))
                  goto Cleanup;
            BusMasterEnabled = TRUE;

            /* Reset the chosen output stream before programming any stream registers. */
            Status = HdaResetOutputStream(StreamOffset);
            if (EFI_ERROR(Status))
              goto Cleanup;
            StreamResetDone = TRUE;

            StreamControl0 = 0;
            Status = gAudioPciIo->Mem.Write(
              gAudioPciIo, EfiPciIoWidthUint8, 0,
              StreamOffset + HDA_STREAM_CTL, 1, &StreamControl0);
            if (EFI_ERROR(Status)) goto Cleanup;
            StreamControl2 = (UINT8)((StreamControl2 & 0x0FU) |
            (HDA_PCM_TEST_STREAM_TAG << 4));
            Status = gAudioPciIo->Mem.Write(
              gAudioPciIo, EfiPciIoWidthUint8, 0,
              StreamOffset + HDA_STREAM_CTL + 2U, 1, &StreamControl2);
            if (EFI_ERROR(Status)) goto Cleanup;
            StreamStatus = HDA_STREAM_STS_CLEAR;
            Status = gAudioPciIo->Mem.Write(
              gAudioPciIo, EfiPciIoWidthUint8, 0,
              StreamOffset + HDA_STREAM_STS, 1, &StreamStatus);
            if (EFI_ERROR(Status)) goto Cleanup;

            {
              UINT32 Cbl = (UINT32)PaddedPcmBytes;
              UINT16 Lvi = 1U;
              UINT16 Format = HDA_PCM_STREAM_FORMAT_48K_16_STEREO;
              UINT32 BdlLow = (UINT32)(DmaDeviceAddress & 0xFFFFFFFFULL);
              UINT32 BdlHigh = (UINT32)(DmaDeviceAddress >> 32);
              Status = gAudioPciIo->Mem.Write(
                gAudioPciIo, EfiPciIoWidthUint32, 0,
                StreamOffset + HDA_STREAM_CBL, 1, &Cbl);
              if (EFI_ERROR(Status)) goto Cleanup;
              Status = gAudioPciIo->Mem.Write(
                gAudioPciIo, EfiPciIoWidthUint16, 0,
                StreamOffset + HDA_STREAM_LVI, 1, &Lvi);
              if (EFI_ERROR(Status)) goto Cleanup;
              Status = gAudioPciIo->Mem.Write(
                gAudioPciIo, EfiPciIoWidthUint16, 0,
                StreamOffset + HDA_STREAM_FMT, 1, &Format);
              if (EFI_ERROR(Status)) goto Cleanup;
              Status = gAudioPciIo->Mem.Write(
                gAudioPciIo, EfiPciIoWidthUint32, 0,
                StreamOffset + HDA_STREAM_BDPL, 1, &BdlLow);
              if (EFI_ERROR(Status)) goto Cleanup;
              Status = gAudioPciIo->Mem.Write(
                gAudioPciIo, EfiPciIoWidthUint32, 0,
                StreamOffset + HDA_STREAM_BDPU, 1, &BdlHigh);
              if (EFI_ERROR(Status)) goto Cleanup;
            }

            /* Program DAC format and stream tag, then enable the speaker pin/amp. */
            Status = HdaWriteCodecVerb(
              (UINT8)DacNid, HDA_VERB_SET_STREAM_FORMAT,
                                       HDA_PCM_STREAM_FORMAT_48K_16_STEREO);
            if (EFI_ERROR(Status)) goto Cleanup;
            Status = HdaWriteCodecVerb(
              (UINT8)DacNid, HDA_VERB_SET_CHANNEL_STREAM_ID,
                                       HDA_PCM_TEST_STREAM_TAG << 4);
            if (EFI_ERROR(Status)) goto Cleanup;
            ConverterStreamAssigned = TRUE;

            Status = HdaWriteCodecVerb(
              gHdaSpeakerPinNid, HDA_VERB_SET_PIN_WIDGET_CONTROL, 0x40U);
            if (EFI_ERROR(Status)) goto Cleanup;
            PinControlChanged = TRUE;

            if ((gHdaSpeakerPinCaps & HDA_PIN_CAP_EAPD) != 0) {
              Status = HdaWriteCodecVerb(
                gHdaSpeakerPinNid, HDA_VERB_SET_EAPD_BTL_ENABLE,
                (PreviousEapd | 0x02U) & 0x07U);
              if (EFI_ERROR(Status)) goto Cleanup;
              EapdChanged = TRUE;
            }

            Status = HdaSetOutputAmpVolume((UINT8)DacNid, DacAmpCaps);
            if (EFI_ERROR(Status)) goto Cleanup;
            Status = HdaSetOutputAmpVolume(gHdaSpeakerPinNid, PinAmpCaps);
            if (EFI_ERROR(Status)) goto Cleanup;

            /* Start the 48 kHz, 16-bit stereo DMA stream for this tone. */
            StreamControl0 = HDA_STREAM_CTL_RUN;
            StreamRunning = TRUE; /* Set before the write so cleanup always tries STOP. */
            Status = gAudioPciIo->Mem.Write(
              gAudioPciIo, EfiPciIoWidthUint8, 0,
              StreamOffset + HDA_STREAM_CTL, 1, &StreamControl0);
            if (EFI_ERROR(Status)) goto Cleanup;

            for (UINTN Attempt = 0; Attempt < 100; Attempt++) {
              Status = gAudioPciIo->Mem.Read(
                gAudioPciIo, EfiPciIoWidthUint8, 0,
                StreamOffset + HDA_STREAM_CTL, 1, &StreamControl0);
              if (EFI_ERROR(Status)) goto Cleanup;
              if ((StreamControl0 & HDA_STREAM_CTL_RUN) != 0)
                break;
              if (Attempt == 99) { Status = EFI_TIMEOUT; goto Cleanup; }
              gBS->Stall(1000);
            }

            gBS->Stall(DurationMs * 1000U);
            Status = gAudioPciIo->Mem.Read(
              gAudioPciIo, EfiPciIoWidthUint32, 0,
              StreamOffset + HDA_STREAM_LPIB, 1, &Lpib);
            if (EFI_ERROR(Status)) goto Cleanup;
            Status = gAudioPciIo->Mem.Read(
              gAudioPciIo, EfiPciIoWidthUint8, 0,
              StreamOffset + HDA_STREAM_STS, 1, &StreamStatus);
            if (EFI_ERROR(Status)) goto Cleanup;
            if (UpdateBootStatus)
              gHdaPcmTestPosition = Lpib;
            if ((StreamStatus & (HDA_STREAM_STS_FIFOE | HDA_STREAM_STS_DESE)) != 0) {
              Status = EFI_DEVICE_ERROR;
              goto Cleanup;
            }
            if (Lpib == 0 && (StreamStatus & HDA_STREAM_STS_BCIS) == 0) {
              Status = EFI_DEVICE_ERROR;
              goto Cleanup;
            }
            Status = EFI_SUCCESS;

            Cleanup:
            /* Stop DMA first; never unmap/free memory while the controller can read it. */
            if (StreamRunning && gAudioPciIo != NULL) {
              StreamControl0 = 0;
              CleanupStatus = gAudioPciIo->Mem.Write(
                gAudioPciIo, EfiPciIoWidthUint8, 0,
                StreamOffset + HDA_STREAM_CTL, 1, &StreamControl0);
              if (!EFI_ERROR(CleanupStatus)) {
                for (UINTN Attempt = 0; Attempt < 100; Attempt++) {
                  CleanupStatus = gAudioPciIo->Mem.Read(
                    gAudioPciIo, EfiPciIoWidthUint8, 0,
                    StreamOffset + HDA_STREAM_CTL, 1, &StreamControl0);
                  if (EFI_ERROR(CleanupStatus) ||
                    (StreamControl0 & HDA_STREAM_CTL_RUN) == 0)
                    break;
                  gBS->Stall(1000);
                }
              }
              if (EFI_ERROR(CleanupStatus) ||
                (StreamControl0 & HDA_STREAM_CTL_RUN) != 0) {
                Status = EFI_DEVICE_ERROR;
              DmaSafeToFree = FALSE;
                } else {
                  StreamRunning = FALSE;
                }
            }

            if (ConverterStreamAssigned)
              (VOID)HdaWriteCodecVerb(
                (UINT8)DacNid, HDA_VERB_SET_CHANNEL_STREAM_ID, 0);
              if (PinControlChanged && HavePreviousPinControl)
                (VOID)HdaWriteCodecVerb(
                  gHdaSpeakerPinNid, HDA_VERB_SET_PIN_WIDGET_CONTROL,
                  PreviousPinControl & 0xFFU);
                if (EapdChanged && HavePreviousEapd)
                  (VOID)HdaWriteCodecVerb(
                    gHdaSpeakerPinNid, HDA_VERB_SET_EAPD_BTL_ENABLE,
                    PreviousEapd & 0x07U);

                  if (StreamResetDone && DmaSafeToFree)
                    (VOID)HdaResetOutputStream(StreamOffset);

            /* If STOP could not be verified, deliberately retain the DMA pages/mapping. */
            if (DmaSafeToFree) {
              if (DmaMapped && DmaMapping != NULL)
                (VOID)gAudioPciIo->Unmap(gAudioPciIo, DmaMapping);
              if (DmaAllocated && DmaHostAddress != NULL)
                (VOID)gAudioPciIo->FreeBuffer(
                  gAudioPciIo, DmaPageCount, DmaHostAddress);
                if (BusMasterEnabled && HavePreviousPciAttributes && !BusMasterWasEnabled)
                  (VOID)gAudioPciIo->Attributes(
                    gAudioPciIo, EfiPciIoAttributeOperationDisable,
                    EFI_PCI_IO_ATTRIBUTE_BUS_MASTER, NULL);
            }

            if (UpdateBootStatus)
              gHdaPcmTestStatus = Status;
            return Status;
            }


            /* -------------------------------------------------------------------------
             * Bad Apple WAV playback.
             * The soundtrack is supplied separately as BadApple.wav in the EFI root.
             * Accepted format: RIFF/WAVE PCM, stereo, signed 16-bit, 48 kHz or 44.1 kHz.
             * Audio is copied into PCI common-buffer DMA memory and played by one HDA
             * output stream while the BAP1 video frames are rendered by the CPU.
             * ------------------------------------------------------------------------- */
            #define BADAPPLE_WAV_MAX_BYTES              (64U * 1024U * 1024U)
            #define BADAPPLE_DMA_STREAM_TAG             1U
            #define BADAPPLE_WAV_CHANNELS               2U
            #define BADAPPLE_WAV_BITS                   16U
            #define BADAPPLE_WAV_BLOCK_ALIGN            4U
            #define BADAPPLE_WAV_RATE_48000             48000U
            #define BADAPPLE_WAV_RATE_44100             44100U
            #define HDA_PCM_RATE_44100                  (1U << 5)
            #define HDA_PCM_STREAM_FORMAT_44100_16_STEREO 0x4011U

            STATIC UINT16 BadAppleReadLe16(CONST UINT8 *P) {
              return (UINT16)((UINT16)P[0] | ((UINT16)P[1] << 8));
            }

            STATIC UINT32 BadAppleReadLe32(CONST UINT8 *P) {
              return (UINT32)P[0] | ((UINT32)P[1] << 8) |
              ((UINT32)P[2] << 16) | ((UINT32)P[3] << 24);
            }

            STATIC EFI_STATUS ReadWholeFileLimited(
              CONST CHAR16 *FileName, UINTN MaxSize, VOID **Buffer, UINTN *BufferSize
            ) {
              EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs = NULL;
              EFI_FILE_PROTOCOL *Root = NULL;
              EFI_FILE_PROTOCOL *File = NULL;
              EFI_FILE_INFO *Info = NULL;
              UINTN InfoSize = 0;
              UINTN FileSize;
              UINTN ReadSize;
              EFI_STATUS Status;
              EFI_STATUS CloseStatus;

              if (FileName == NULL || Buffer == NULL || BufferSize == NULL)
                return EFI_INVALID_PARAMETER;
              *Buffer = NULL;
              *BufferSize = 0;

              Status = gBS->LocateProtocol(
                &gEfiSimpleFileSystemProtocolGuid, NULL, (VOID **)&Fs);
              if (EFI_ERROR(Status)) return Status;
              Status = Fs->OpenVolume(Fs, &Root);
              if (EFI_ERROR(Status)) return Status;
              Status = Root->Open(Root, &File, (CHAR16 *)FileName,
                                  EFI_FILE_MODE_READ, 0);
              if (EFI_ERROR(Status)) {
                Root->Close(Root);
                return Status;
              }

              Status = File->GetInfo(File, &gEfiFileInfoGuid, &InfoSize, NULL);
              if (Status != EFI_BUFFER_TOO_SMALL) {
                if (!EFI_ERROR(Status)) Status = EFI_DEVICE_ERROR;
                File->Close(File);
                Root->Close(Root);
                return Status;
              }
              Status = gBS->AllocatePool(EfiLoaderData, InfoSize, (VOID **)&Info);
              if (EFI_ERROR(Status)) {
                File->Close(File);
                Root->Close(Root);
                return Status;
              }
              Status = File->GetInfo(File, &gEfiFileInfoGuid, &InfoSize, Info);
              if (EFI_ERROR(Status)) {
                gBS->FreePool(Info);
                File->Close(File);
                Root->Close(Root);
                return Status;
              }
              if (Info->FileSize > (UINT64)MaxSize ||
                Info->FileSize > (UINT64)(~(UINTN)0) - 1U) {
                gBS->FreePool(Info);
              File->Close(File);
              Root->Close(Root);
              return EFI_BAD_BUFFER_SIZE;
                }
                FileSize = (UINTN)Info->FileSize;
                gBS->FreePool(Info);

                Status = gBS->AllocatePool(EfiLoaderData, FileSize + 1U, Buffer);
                if (EFI_ERROR(Status)) {
                  File->Close(File);
                  Root->Close(Root);
                  return Status;
                }
                ReadSize = FileSize;
                if (FileSize != 0)
                  Status = File->Read(File, &ReadSize, *Buffer);
              if (!EFI_ERROR(Status) && ReadSize != FileSize)
                Status = EFI_DEVICE_ERROR;
              if (EFI_ERROR(Status)) {
                gBS->FreePool(*Buffer);
                *Buffer = NULL;
                *BufferSize = 0;
              } else {
                ((UINT8 *)(*Buffer))[FileSize] = 0;
                *BufferSize = FileSize;
              }

              CloseStatus = File->Close(File);
              Root->Close(Root);
              if (!EFI_ERROR(Status) && EFI_ERROR(CloseStatus)) {
                Status = CloseStatus;
                if (*Buffer != NULL) {
                  gBS->FreePool(*Buffer);
                  *Buffer = NULL;
                  *BufferSize = 0;
                }
              }
              return Status;
            }

            STATIC EFI_STATUS ParseBadAppleWav(
              CONST UINT8 *Bytes, UINTN FileSize,
              CONST UINT8 **PcmData, UINTN *PcmBytes,
              UINT32 *SampleRate, UINT16 *StreamFormat
            ) {
              UINT64 RiffEnd;
              UINTN Offset;
              BOOLEAN HaveFormat = FALSE;
              BOOLEAN HaveData = FALSE;
              UINT16 AudioFormat = 0;
              UINT16 Channels = 0;
              UINT16 BitsPerSample = 0;
              UINT16 BlockAlign = 0;
              UINT32 Rate = 0;
              UINT32 ByteRate = 0;
              CONST UINT8 *Data = NULL;
              UINT32 DataBytes = 0;

              if (Bytes == NULL || PcmData == NULL || PcmBytes == NULL ||
                SampleRate == NULL || StreamFormat == NULL)
                return EFI_INVALID_PARAMETER;
              if (FileSize < 44U ||
                Bytes[0] != 'R' || Bytes[1] != 'I' ||
                Bytes[2] != 'F' || Bytes[3] != 'F' ||
                Bytes[8] != 'W' || Bytes[9] != 'A' ||
                Bytes[10] != 'V' || Bytes[11] != 'E')
                return EFI_COMPROMISED_DATA;

              RiffEnd = (UINT64)BadAppleReadLe32(Bytes + 4) + 8ULL;
              if (RiffEnd > (UINT64)FileSize || RiffEnd < 12ULL)
                return EFI_COMPROMISED_DATA;

              Offset = 12U;
              while ((UINT64)Offset + 8ULL <= RiffEnd) {
                CONST UINT8 *Chunk = Bytes + Offset;
                UINT32 ChunkBytes = BadAppleReadLe32(Chunk + 4);
                UINT64 ChunkDataEnd = (UINT64)Offset + 8ULL + ChunkBytes;
                UINT64 NextChunk = ChunkDataEnd + (ChunkBytes & 1U);
                if (ChunkDataEnd > RiffEnd || NextChunk > RiffEnd)
                  return EFI_COMPROMISED_DATA;

                if (Chunk[0] == 'f' && Chunk[1] == 'm' &&
                  Chunk[2] == 't' && Chunk[3] == ' ') {
                  if (ChunkBytes < 16U) return EFI_COMPROMISED_DATA;
                  AudioFormat = BadAppleReadLe16(Chunk + 8);
                  Channels = BadAppleReadLe16(Chunk + 10);
                Rate = BadAppleReadLe32(Chunk + 12);
                ByteRate = BadAppleReadLe32(Chunk + 16);
                BlockAlign = BadAppleReadLe16(Chunk + 20);
                BitsPerSample = BadAppleReadLe16(Chunk + 22);
                HaveFormat = TRUE;
                  } else if (Chunk[0] == 'd' && Chunk[1] == 'a' &&
                    Chunk[2] == 't' && Chunk[3] == 'a') {
                    Data = Chunk + 8;
                  DataBytes = ChunkBytes;
                  HaveData = TRUE;
                    }
                    Offset = (UINTN)NextChunk;
              }

              if (!HaveFormat || !HaveData || Data == NULL || DataBytes == 0 ||
                (UINT64)(Data - Bytes) + DataBytes > RiffEnd)
                return EFI_COMPROMISED_DATA;
              if (AudioFormat != 1U || Channels != BADAPPLE_WAV_CHANNELS ||
                BitsPerSample != BADAPPLE_WAV_BITS ||
                BlockAlign != BADAPPLE_WAV_BLOCK_ALIGN ||
                ByteRate != Rate * BADAPPLE_WAV_BLOCK_ALIGN ||
                (DataBytes % BADAPPLE_WAV_BLOCK_ALIGN) != 0)
                return EFI_UNSUPPORTED;
              if (DataBytes > BADAPPLE_WAV_MAX_BYTES)
                return EFI_BAD_BUFFER_SIZE;

              if (Rate == BADAPPLE_WAV_RATE_48000)
                *StreamFormat = HDA_PCM_STREAM_FORMAT_48K_16_STEREO;
              else if (Rate == BADAPPLE_WAV_RATE_44100)
                *StreamFormat = HDA_PCM_STREAM_FORMAT_44100_16_STEREO;
              else
                return EFI_UNSUPPORTED;

              *PcmData = Data;
              *PcmBytes = (UINTN)DataBytes;
              *SampleRate = Rate;
              return EFI_SUCCESS;
            }

            typedef struct {
              BOOLEAN Active;
              BOOLEAN DmaAllocated;
              BOOLEAN DmaMapped;
              BOOLEAN BusMasterEnabled;
              BOOLEAN BusMasterWasEnabled;
              BOOLEAN HavePreviousPciAttributes;
              BOOLEAN StreamResetDone;
              BOOLEAN StreamRunning;
              BOOLEAN ConverterStreamAssigned;
              BOOLEAN PinControlChanged;
              BOOLEAN EapdChanged;
              BOOLEAN HavePreviousPinControl;
              BOOLEAN HavePreviousEapd;
              UINT8 DacNid;
              UINT32 StreamOffset;
              UINT8 StreamControl2;
              UINT32 PreviousPinControl;
              UINT32 PreviousEapd;
              UINT64 PreviousPciAttributes;
              UINTN DmaPageCount;
              UINTN DmaAllocationBytes;
              VOID *DmaHostAddress;
              VOID *DmaMapping;
              EFI_PHYSICAL_ADDRESS DmaDeviceAddress;
            } BADAPPLE_AUDIO_CONTEXT;

            STATIC BADAPPLE_AUDIO_CONTEXT gBadAppleAudioContext;

            STATIC EFI_STATUS HdaStopBadAppleAudio(BADAPPLE_AUDIO_CONTEXT *Ctx) {
              EFI_STATUS Status = EFI_SUCCESS;
              EFI_STATUS OpStatus;
              UINT8 Control0 = 0;
              BOOLEAN DmaSafeToFree = TRUE;

              if (Ctx == NULL) return EFI_INVALID_PARAMETER;
              if (!Ctx->Active && !Ctx->DmaAllocated && !Ctx->DmaMapped &&
                !Ctx->BusMasterEnabled)
                return EFI_SUCCESS;

              if (Ctx->StreamRunning && gAudioPciIo != NULL) {
                OpStatus = gAudioPciIo->Mem.Write(
                  gAudioPciIo, EfiPciIoWidthUint8, 0,
                  Ctx->StreamOffset + HDA_STREAM_CTL, 1, &Control0);
                if (!EFI_ERROR(OpStatus)) {
                  for (UINTN Attempt = 0; Attempt < 200U; Attempt++) {
                    OpStatus = gAudioPciIo->Mem.Read(
                      gAudioPciIo, EfiPciIoWidthUint8, 0,
                      Ctx->StreamOffset + HDA_STREAM_CTL, 1, &Control0);
                    if (EFI_ERROR(OpStatus) ||
                      (Control0 & HDA_STREAM_CTL_RUN) == 0)
                      break;
                    gBS->Stall(1000);
                  }
                }
                if (EFI_ERROR(OpStatus) ||
                  (Control0 & HDA_STREAM_CTL_RUN) != 0) {
                  Status = EFI_DEVICE_ERROR;
                DmaSafeToFree = FALSE;
                  } else {
                    Ctx->StreamRunning = FALSE;
                  }
              }

              if (!DmaSafeToFree) {
                Ctx->Active = FALSE;
                return Status; /* Keep mapped DMA memory alive if the controller may use it. */
              }

              if (Ctx->ConverterStreamAssigned) {
                OpStatus = HdaWriteCodecVerb(
                  Ctx->DacNid, HDA_VERB_SET_CHANNEL_STREAM_ID, 0);
                if (EFI_ERROR(OpStatus) && !EFI_ERROR(Status)) Status = OpStatus;
              }
              if (Ctx->PinControlChanged && Ctx->HavePreviousPinControl) {
                OpStatus = HdaWriteCodecVerb(
                  gHdaSpeakerPinNid, HDA_VERB_SET_PIN_WIDGET_CONTROL,
                  Ctx->PreviousPinControl & 0xFFU);
                if (EFI_ERROR(OpStatus) && !EFI_ERROR(Status)) Status = OpStatus;
              }
              if (Ctx->EapdChanged && Ctx->HavePreviousEapd) {
                OpStatus = HdaWriteCodecVerb(
                  gHdaSpeakerPinNid, HDA_VERB_SET_EAPD_BTL_ENABLE,
                  Ctx->PreviousEapd & 0x07U);
                if (EFI_ERROR(OpStatus) && !EFI_ERROR(Status)) Status = OpStatus;
              }
              if (Ctx->StreamResetDone) {
                OpStatus = HdaResetOutputStream(Ctx->StreamOffset);
                if (EFI_ERROR(OpStatus) && !EFI_ERROR(Status)) Status = OpStatus;
              }

              if (Ctx->DmaMapped && Ctx->DmaMapping != NULL) {
                OpStatus = gAudioPciIo->Unmap(gAudioPciIo, Ctx->DmaMapping);
                if (EFI_ERROR(OpStatus)) {
                  Ctx->Active = FALSE;
                  return OpStatus; /* Keep the common buffer allocated if unmap failed. */
                }
                Ctx->DmaMapped = FALSE;
                Ctx->DmaMapping = NULL;
              }
              if (Ctx->DmaAllocated && Ctx->DmaHostAddress != NULL) {
                OpStatus = gAudioPciIo->FreeBuffer(
                  gAudioPciIo, Ctx->DmaPageCount, Ctx->DmaHostAddress);
                if (EFI_ERROR(OpStatus)) {
                  Ctx->Active = FALSE;
                  return OpStatus;
                }
                Ctx->DmaAllocated = FALSE;
                Ctx->DmaHostAddress = NULL;
              }
              if (Ctx->BusMasterEnabled && Ctx->HavePreviousPciAttributes &&
                !Ctx->BusMasterWasEnabled) {
                OpStatus = gAudioPciIo->Attributes(
                  gAudioPciIo, EfiPciIoAttributeOperationDisable,
                  EFI_PCI_IO_ATTRIBUTE_BUS_MASTER, NULL);
                if (EFI_ERROR(OpStatus)) {
                  Ctx->Active = FALSE;
                  return OpStatus;
                }
                Ctx->BusMasterEnabled = FALSE;
                }

                gBS->SetMem(Ctx, sizeof(*Ctx), 0);
                return Status;
            }

            STATIC EFI_STATUS HdaStartBadAppleAudio(
              CONST UINT8 *PcmData, UINTN PcmBytes, UINT32 SampleRate,
              UINT16 StreamFormat, BADAPPLE_AUDIO_CONTEXT *Ctx
            ) {
              EFI_STATUS Status = EFI_NOT_READY;
              EFI_STATUS CleanupStatus;
              UINT32 DacWidgetCaps = 0;
              UINT32 PcmRateCaps = 0;
              UINT32 PcmFormatCaps = 0;
              UINT32 DacAmpCaps = 0;
              UINT32 PinAmpCaps = 0;
              UINT32 RequiredRateBit;
              UINT32 StreamOffset = 0;
              UINT32 PaddedBytes32;
              UINTN PaddedBytes;
              UINTN AllocationBytes;
              UINTN MapBytes;
              UINTN HalfBytes;
              UINT8 StreamControl2 = 0;
              UINT8 StreamControl0 = 0;
              UINT8 StreamStatus = HDA_STREAM_STS_CLEAR;
              UINT32 BdlLow;
              UINT32 BdlHigh;
              UINT32 Cbl;
              UINT16 Lvi = 1U;
              UINT32 PinControl = 0;
              UINT32 Eapd = 0;
              UINT64 PreviousAttributes = 0;
              BOOLEAN HaveAttributes = FALSE;
              HDA_PCM_BDLE *Bdl;
              UINT8 *DmaBytes;
              UINTN PageCount;

              if (Ctx == NULL || PcmData == NULL || PcmBytes == 0 ||
                (PcmBytes & 3U) != 0 ||
                (SampleRate != BADAPPLE_WAV_RATE_48000 &&
                SampleRate != BADAPPLE_WAV_RATE_44100))
                return EFI_INVALID_PARAMETER;
              gBS->SetMem(Ctx, sizeof(*Ctx), 0);

              if (gAudioControllerKind != AudioControllerHda ||
                gHdaInitStatus != EFI_SUCCESS ||
                gHdaCodecQueryStatus != EFI_SUCCESS ||
                gHdaSpeakerScanStatus != EFI_SUCCESS ||
                gHdaSpeakerConnectionStatus != EFI_SUCCESS ||
                gHdaSpeakerPinNid == 0xFF ||
                gHdaSpeakerConnectionNid > 0x7FU ||
                gHdaSpeakerConnectionIsRange ||
                gHdaSpeakerConnectedWidgetStatus != EFI_SUCCESS ||
                gHdaSpeakerConnectedWidgetType != 0x00U) {
                Status = EFI_UNSUPPORTED;
              goto Fail;
                }
                if ((gHdaSpeakerPinCaps & HDA_PIN_CAP_OUTPUT) == 0) {
                  Status = EFI_UNSUPPORTED;
                  goto Fail;
                }
                if (PcmBytes > 0xFFFFFF00U) {
                  Status = EFI_BAD_BUFFER_SIZE;
                  goto Fail;
                }

                Ctx->DacNid = (UINT8)gHdaSpeakerConnectionNid;
                Status = HdaGetParameterAtNode(
                  Ctx->DacNid, HDA_PARAM_WIDGET_CAPABILITIES, &DacWidgetCaps);
                if (EFI_ERROR(Status)) goto Fail;
                if (((DacWidgetCaps >> 20) & 0x0FU) != 0x00U ||
                  (DacWidgetCaps & 0x01U) == 0) {
                  Status = EFI_UNSUPPORTED;
                goto Fail;
                  }
                  Status = HdaGetParameterAtNode(
                    Ctx->DacNid, HDA_PARAM_PCM_RATES, &PcmRateCaps);
                  if (EFI_ERROR(Status)) goto Fail;
                  Status = HdaGetParameterAtNode(
                    Ctx->DacNid, HDA_PARAM_STREAM_FORMATS, &PcmFormatCaps);
                  if (EFI_ERROR(Status)) goto Fail;
                  RequiredRateBit = (SampleRate == BADAPPLE_WAV_RATE_48000) ?
                  HDA_PCM_RATE_48000 : HDA_PCM_RATE_44100;
                  if ((PcmRateCaps & RequiredRateBit) == 0 ||
                    (PcmRateCaps & HDA_PCM_SIZE_16BIT) == 0 ||
                    (PcmFormatCaps & HDA_PCM_FORMAT_PCM) == 0) {
                    Status = EFI_UNSUPPORTED;
                  goto Fail;
                    }
                    Status = HdaGetParameterAtNode(
                      Ctx->DacNid, HDA_PARAM_OUTPUT_AMP_CAPABILITIES, &DacAmpCaps);
                    if (EFI_ERROR(Status)) goto Fail;
                    Status = HdaGetParameterAtNode(
                      gHdaSpeakerPinNid, HDA_PARAM_OUTPUT_AMP_CAPABILITIES, &PinAmpCaps);
                    if (EFI_ERROR(Status)) goto Fail;

                    Status = HdaSendImmediateCommandToNode(
                      gHdaCodecAddress, gHdaSpeakerPinNid,
                      HDA_VERB_GET_PIN_WIDGET_CONTROL, &PinControl);
                    if (EFI_ERROR(Status)) goto Fail;
                    Ctx->PreviousPinControl = PinControl;
              Ctx->HavePreviousPinControl = TRUE;

              if ((gHdaSpeakerPinCaps & HDA_PIN_CAP_EAPD) != 0) {
                Status = HdaSendImmediateCommandToNode(
                  gHdaCodecAddress, gHdaSpeakerPinNid,
                  HDA_VERB_GET_EAPD_BTL_ENABLE, &Eapd);
                if (EFI_ERROR(Status)) goto Fail;
                Ctx->PreviousEapd = Eapd;
                Ctx->HavePreviousEapd = TRUE;
              }

              Status = HdaFindFreeOutputStream(&StreamOffset, &StreamControl2);
              if (EFI_ERROR(Status)) goto Fail;
              Ctx->StreamOffset = StreamOffset;
              Ctx->StreamControl2 = StreamControl2;

              Status = HdaWriteCodecVerb(
                gHdaAudioFunctionGroupNid, HDA_VERB_SET_POWER_STATE, 0);
              if (EFI_ERROR(Status)) goto Fail;
              Status = HdaWriteCodecVerb(
                Ctx->DacNid, HDA_VERB_SET_POWER_STATE, 0);
              if (EFI_ERROR(Status)) goto Fail;
              Status = HdaWriteCodecVerb(
                gHdaSpeakerPinNid, HDA_VERB_SET_POWER_STATE, 0);
              if (EFI_ERROR(Status)) goto Fail;
              gBS->Stall(10000);

              PaddedBytes = (PcmBytes + 255U) & ~((UINTN)255U);
              if (PaddedBytes < PcmBytes || PaddedBytes > 0xFFFFFF00U) {
                Status = EFI_BAD_BUFFER_SIZE;
                goto Fail;
              }
              if (PaddedBytes > 0xFFFFFFFFU) {
                Status = EFI_BAD_BUFFER_SIZE;
                goto Fail;
              }
              PaddedBytes32 = (UINT32)PaddedBytes;
              HalfBytes = PaddedBytes / 2U;
              if ((HalfBytes & 0x7FU) != 0 || HalfBytes == 0) {
                Status = EFI_BAD_BUFFER_SIZE;
                goto Fail;
              }
              if (PaddedBytes > (~(UINTN)0) - EFI_PAGE_SIZE) {
                Status = EFI_BAD_BUFFER_SIZE;
                goto Fail;
              }
              AllocationBytes = EFI_PAGE_SIZE + PaddedBytes;
              PageCount = EFI_SIZE_TO_PAGES(AllocationBytes);
              if (PageCount == 0 || PageCount > 0x10000U) {
                Status = EFI_BAD_BUFFER_SIZE;
                goto Fail;
              }
              Ctx->DmaPageCount = PageCount;
              Ctx->DmaAllocationBytes = PageCount * EFI_PAGE_SIZE;

              Status = gAudioPciIo->AllocateBuffer(
                gAudioPciIo, AllocateAnyPages, EfiBootServicesData,
                PageCount, &Ctx->DmaHostAddress, 0);
              if (EFI_ERROR(Status) || Ctx->DmaHostAddress == NULL) {
                if (!EFI_ERROR(Status)) Status = EFI_OUT_OF_RESOURCES;
                goto Fail;
              }
              Ctx->DmaAllocated = TRUE;
              gBS->SetMem(Ctx->DmaHostAddress, Ctx->DmaAllocationBytes, 0);

              MapBytes = Ctx->DmaAllocationBytes;
              Status = gAudioPciIo->Map(
                gAudioPciIo, EfiPciIoOperationBusMasterCommonBuffer,
                Ctx->DmaHostAddress, &MapBytes,
                &Ctx->DmaDeviceAddress, &Ctx->DmaMapping);
              if (EFI_ERROR(Status)) goto Fail;
              Ctx->DmaMapped = TRUE;
              if (MapBytes < Ctx->DmaAllocationBytes ||
                Ctx->DmaDeviceAddress == 0 ||
                (Ctx->DmaDeviceAddress & 0x7FU) != 0) {
                Status = EFI_DEVICE_ERROR;
              goto Fail;
                }
                if ((gHdaGlobalCapabilities & 0x0001U) == 0 &&
                  (Ctx->DmaDeviceAddress + Ctx->DmaAllocationBytes - 1U) > 0xFFFFFFFFULL) {
                  Status = EFI_UNSUPPORTED;
                goto Fail;
                  }

                  DmaBytes = (UINT8 *)Ctx->DmaHostAddress;
                  Bdl = (HDA_PCM_BDLE *)Ctx->DmaHostAddress;
                  gBS->CopyMem(DmaBytes + EFI_PAGE_SIZE, (VOID *)PcmData, PcmBytes);
                  _mm_sfence();

                  Bdl[0].Address = Ctx->DmaDeviceAddress + EFI_PAGE_SIZE;
                  Bdl[0].Length = (UINT32)HalfBytes;
                  Bdl[0].Flags = 0;
                  Bdl[1].Address = Ctx->DmaDeviceAddress + EFI_PAGE_SIZE + HalfBytes;
                  Bdl[1].Length = (UINT32)HalfBytes;
                  Bdl[1].Flags = 1U;
                  _mm_sfence();

                  Status = gAudioPciIo->Attributes(
                    gAudioPciIo, EfiPciIoAttributeOperationGet, 0, &PreviousAttributes);
                  if (!EFI_ERROR(Status)) {
                    HaveAttributes = TRUE;
                    Ctx->HavePreviousPciAttributes = TRUE;
                    Ctx->PreviousPciAttributes = PreviousAttributes;
                    Ctx->BusMasterWasEnabled =
                    (BOOLEAN)((PreviousAttributes & EFI_PCI_IO_ATTRIBUTE_BUS_MASTER) != 0);
                  }
                  Status = gAudioPciIo->Attributes(
                    gAudioPciIo, EfiPciIoAttributeOperationEnable,
                    EFI_PCI_IO_ATTRIBUTE_BUS_MASTER, NULL);
                  if (EFI_ERROR(Status)) goto Fail;
                  Ctx->BusMasterEnabled = TRUE;

              Status = HdaResetOutputStream(StreamOffset);
              if (EFI_ERROR(Status)) goto Fail;
              Ctx->StreamResetDone = TRUE;

              StreamControl0 = 0;
              Status = gAudioPciIo->Mem.Write(
                gAudioPciIo, EfiPciIoWidthUint8, 0,
                StreamOffset + HDA_STREAM_CTL, 1, &StreamControl0);
              if (EFI_ERROR(Status)) goto Fail;
              StreamControl2 = (UINT8)((StreamControl2 & 0x0FU) |
              (BADAPPLE_DMA_STREAM_TAG << 4));
              Status = gAudioPciIo->Mem.Write(
                gAudioPciIo, EfiPciIoWidthUint8, 0,
                StreamOffset + HDA_STREAM_CTL + 2U, 1, &StreamControl2);
              if (EFI_ERROR(Status)) goto Fail;
              Status = gAudioPciIo->Mem.Write(
                gAudioPciIo, EfiPciIoWidthUint8, 0,
                StreamOffset + HDA_STREAM_STS, 1, &StreamStatus);
              if (EFI_ERROR(Status)) goto Fail;

              Cbl = PaddedBytes32;
              BdlLow = (UINT32)(Ctx->DmaDeviceAddress & 0xFFFFFFFFULL);
              BdlHigh = (UINT32)(Ctx->DmaDeviceAddress >> 32);
              Status = gAudioPciIo->Mem.Write(
                gAudioPciIo, EfiPciIoWidthUint32, 0,
                StreamOffset + HDA_STREAM_CBL, 1, &Cbl);
              if (EFI_ERROR(Status)) goto Fail;
              Status = gAudioPciIo->Mem.Write(
                gAudioPciIo, EfiPciIoWidthUint16, 0,
                StreamOffset + HDA_STREAM_LVI, 1, &Lvi);
              if (EFI_ERROR(Status)) goto Fail;
              Status = gAudioPciIo->Mem.Write(
                gAudioPciIo, EfiPciIoWidthUint16, 0,
                StreamOffset + HDA_STREAM_FMT, 1, &StreamFormat);
              if (EFI_ERROR(Status)) goto Fail;
              Status = gAudioPciIo->Mem.Write(
                gAudioPciIo, EfiPciIoWidthUint32, 0,
                StreamOffset + HDA_STREAM_BDPL, 1, &BdlLow);
              if (EFI_ERROR(Status)) goto Fail;
              Status = gAudioPciIo->Mem.Write(
                gAudioPciIo, EfiPciIoWidthUint32, 0,
                StreamOffset + HDA_STREAM_BDPU, 1, &BdlHigh);
              if (EFI_ERROR(Status)) goto Fail;

              Status = HdaWriteCodecVerb(
                Ctx->DacNid, HDA_VERB_SET_STREAM_FORMAT, StreamFormat);
              if (EFI_ERROR(Status)) goto Fail;
              Status = HdaWriteCodecVerb(
                Ctx->DacNid, HDA_VERB_SET_CHANNEL_STREAM_ID,
                BADAPPLE_DMA_STREAM_TAG << 4);
              if (EFI_ERROR(Status)) goto Fail;
              Ctx->ConverterStreamAssigned = TRUE;

              Status = HdaWriteCodecVerb(
                gHdaSpeakerPinNid, HDA_VERB_SET_PIN_WIDGET_CONTROL, 0x40U);
              if (EFI_ERROR(Status)) goto Fail;
              Ctx->PinControlChanged = TRUE;
              if ((gHdaSpeakerPinCaps & HDA_PIN_CAP_EAPD) != 0) {
                Status = HdaWriteCodecVerb(
                  gHdaSpeakerPinNid, HDA_VERB_SET_EAPD_BTL_ENABLE,
                  (Ctx->PreviousEapd | 0x02U) & 0x07U);
                if (EFI_ERROR(Status)) goto Fail;
                Ctx->EapdChanged = TRUE;
              }
              Status = HdaSetOutputAmpVolume(Ctx->DacNid, DacAmpCaps);
              if (EFI_ERROR(Status)) goto Fail;
              Status = HdaSetOutputAmpVolume(gHdaSpeakerPinNid, PinAmpCaps);
              if (EFI_ERROR(Status)) goto Fail;

              StreamControl0 = HDA_STREAM_CTL_RUN;
              Ctx->StreamRunning = TRUE;
              Status = gAudioPciIo->Mem.Write(
                gAudioPciIo, EfiPciIoWidthUint8, 0,
                StreamOffset + HDA_STREAM_CTL, 1, &StreamControl0);
              if (EFI_ERROR(Status)) goto Fail;
              for (UINTN Attempt = 0; Attempt < 100U; Attempt++) {
                Status = gAudioPciIo->Mem.Read(
                  gAudioPciIo, EfiPciIoWidthUint8, 0,
                  StreamOffset + HDA_STREAM_CTL, 1, &StreamControl0);
                if (EFI_ERROR(Status)) goto Fail;
                if ((StreamControl0 & HDA_STREAM_CTL_RUN) != 0)
                  break;
                if (Attempt == 99U) { Status = EFI_TIMEOUT; goto Fail; }
                gBS->Stall(1000);
              }

              Ctx->Active = TRUE;
              return EFI_SUCCESS;

              Fail:
              /* Release any partially configured stream before returning the error. */
              CleanupStatus = HdaStopBadAppleAudio(Ctx);
              if (EFI_ERROR(CleanupStatus) && !EFI_ERROR(Status))
                Status = CleanupStatus;
              (VOID)HaveAttributes;
              return Status;
            }

            /*
             * Automatic tone routing:
             *   1. Prefer the initialized Intel HD Audio PCM path.
             *   2. Synthesize PC-speaker-style square waves as 48 kHz, 16-bit stereo PCM.
             *   3. Fall back to the original PIT speaker when HDA is unavailable/busy.
             *
             * A separate context keeps short UI tones independent of Bad Apple playback.
             */
            #define HDA_TONE_PCM_RATE              48000U
            #define HDA_TONE_ASYNC_BUFFER_MS       3000U
            #define HDA_TONE_MAX_DURATION_MS       10000U
            #define HDA_TONE_AMPLITUDE             HDA_PCM_TONE_AMPLITUDE

            STATIC BADAPPLE_AUDIO_CONTEXT gHdaToneAudioContext;

            STATIC BOOLEAN HdaPcmToneHasResources(VOID) {
              return (BOOLEAN)(gHdaToneAudioContext.Active ||
              gHdaToneAudioContext.DmaAllocated ||
              gHdaToneAudioContext.DmaMapped ||
              gHdaToneAudioContext.BusMasterEnabled);
            }

            STATIC EFI_STATUS HdaStopPcmTone(VOID) {
              if (!HdaPcmToneHasResources())
                return EFI_SUCCESS;
              return HdaStopBadAppleAudio(&gHdaToneAudioContext);
            }

            STATIC EFI_STATUS HdaStartPcmTone(UINT32 FrequencyHz, UINT32 DurationMs) {
              EFI_STATUS Status;
              VOID *PcmBuffer = NULL;
              UINT64 FrameCount64;
              UINT64 PcmBytes64;
              UINTN FrameCount;
              UINTN PcmBytes;
              INT16 *Samples;
              UINT32 Phase = 0;

              if (FrequencyHz == 0 || DurationMs == 0 ||
                FrequencyHz >= HDA_TONE_PCM_RATE / 2U ||
                DurationMs > HDA_TONE_MAX_DURATION_MS)
                return EFI_INVALID_PARAMETER;

              /* Do not disturb the soundtrack while Bad Apple owns the speaker DAC. */
              if (gBadAppleAudioContext.Active)
                return EFI_NOT_READY;

              if (gAudioControllerKind != AudioControllerHda ||
                gHdaInitStatus != EFI_SUCCESS ||
                gHdaCodecQueryStatus != EFI_SUCCESS ||
                gHdaSpeakerConnectionStatus != EFI_SUCCESS)
                return EFI_UNSUPPORTED;

              /* A new note replaces any previous HDA tone that is still active. */
              if (HdaPcmToneHasResources()) {
                Status = HdaStopPcmTone();
                if (EFI_ERROR(Status))
                  return Status;
              }

              FrameCount64 = ((UINT64)HDA_TONE_PCM_RATE * DurationMs + 999U) / 1000U;
              PcmBytes64 = FrameCount64 * 4U; /* 16-bit left + 16-bit right */
              if (FrameCount64 == 0 || FrameCount64 > (UINT64)(~(UINTN)0) / 4U ||
                PcmBytes64 > 0xFFFFFF00U)
                return EFI_BAD_BUFFER_SIZE;

              FrameCount = (UINTN)FrameCount64;
              PcmBytes = (UINTN)PcmBytes64;
              Status = gBS->AllocatePool(EfiBootServicesData, PcmBytes, &PcmBuffer);
              if (EFI_ERROR(Status) || PcmBuffer == NULL) {
                if (!EFI_ERROR(Status)) Status = EFI_OUT_OF_RESOURCES;
                return Status;
              }

              Samples = (INT16 *)PcmBuffer;
              for (UINTN Frame = 0; Frame < FrameCount; Frame++) {
                INT16 Sample;
                Phase += FrequencyHz;
                if (Phase >= HDA_TONE_PCM_RATE)
                  Phase -= HDA_TONE_PCM_RATE;
                Sample = (Phase < (HDA_TONE_PCM_RATE / 2U)) ?
                (INT16)HDA_TONE_AMPLITUDE : (INT16)-HDA_TONE_AMPLITUDE;
                Samples[Frame * 2U] = Sample;
                Samples[Frame * 2U + 1U] = Sample;
              }

              /* HdaStartBadAppleAudio copies samples into its mapped DMA buffer. */
              Status = HdaStartBadAppleAudio(
                (CONST UINT8 *)PcmBuffer, PcmBytes, HDA_TONE_PCM_RATE,
                                             HDA_PCM_STREAM_FORMAT_48K_16_STEREO, &gHdaToneAudioContext);
              gBS->FreePool(PcmBuffer);
              return Status;
            }

            /* PIT can only approximate PCM as a sequence of simple tones. */
            STATIC VOID StopPitSpeaker(VOID);
            STATIC VOID PlayTonePit(UINT32 FreqHz, UINT32 DurationMs);

            STATIC UINT32 GetBadApplePitFrameFrequency(
              CONST UINT8 *Pcm, UINTN PcmBytes, UINT32 SampleRate,
              UINT32 Fps, UINT32 FrameIndex) {
              UINT64 FirstSample, LastSample;
              UINTN TotalSamples, SampleCount;
              INT32 Previous = 0;
              UINTN Crossings = 0;
              BOOLEAN HavePrevious = FALSE;

              if (Pcm == NULL || SampleRate == 0 || Fps == 0 || PcmBytes < 4U)
                return 0;
              TotalSamples = PcmBytes / 4U;
              FirstSample = ((UINT64)FrameIndex * SampleRate) / Fps;
              LastSample = ((UINT64)(FrameIndex + 1U) * SampleRate) / Fps;
              if (FirstSample >= TotalSamples) return 0;
              if (LastSample > TotalSamples) LastSample = TotalSamples;
              SampleCount = (UINTN)(LastSample - FirstSample);
              if (SampleCount < 2U) return 0;

              for (UINTN I = 0; I < SampleCount; I++) {
                UINTN Offset = ((UINTN)FirstSample + I) * 4U;
                INT16 Left = (INT16)((UINT16)Pcm[Offset] |
                ((UINT16)Pcm[Offset + 1U] << 8));
                INT16 Right = (INT16)((UINT16)Pcm[Offset + 2U] |
                ((UINT16)Pcm[Offset + 3U] << 8));
                INT32 Mono = (INT32)Left + (INT32)Right;
                if (Mono != 0) {
                  INT32 Sign = (Mono > 0) ? 1 : -1;
                  if (HavePrevious && Sign != Previous) Crossings++;
                  Previous = Sign;
                  HavePrevious = TRUE;
                }
              }
              if (Crossings == 0) return 0;
              {
                UINT64 Frequency = ((UINT64)Crossings * SampleRate) /
                ((UINT64)SampleCount * 2ULL);
                if (Frequency < 60ULL) Frequency = 60ULL;
                if (Frequency > 4000ULL) Frequency = 4000ULL;
                return (UINT32)Frequency;
              }
              }

              /* BAP1: 16-byte header followed by row-padded, MSB-first monochrome frames. */
              STATIC EFI_STATUS RunBadAppleFullscreen(VOID) {
                VOID *VideoBuffer = NULL;
                VOID *WaveBuffer = NULL;
                UINTN VideoSize = 0;
                UINTN WaveFileSize = 0;
                CONST UINT8 *WaveData = NULL;
                UINTN WaveBytes = 0;
                UINT32 WaveRate = 0;
                UINT16 WaveStreamFormat = 0;
                UINTN HeaderSize = 16U;
                UINTN MaxVideoBytes = 32U * 1024U * 1024U;
                UINTN RowBytes;
                UINTN FrameBytes;
                UINTN Width, Height, Fps;
                UINT32 FrameCount;
                UINT64 FrameBytes64;
                UINT64 ExpectedSize;
                UINT64 VideoDurationUs;
                UINT64 AudioDurationUs;
                UINT64 DurationDifference;
                UINT32 ScreenW, ScreenH, DestW, DestH, DestX, DestY;
                UINT32 FrameDelayUs;
                UINT64 PlaybackStartTsc;
                UINT64 TscPerFrame;
                BOOLEAN StopPlayback = FALSE;
                BOOLEAN PitFallback = FALSE;
                EFI_STATUS Status;
                EFI_STATUS AudioStopStatus;

                Status = ReadWholeFileLimited(
                  L"BadApple.bap", MaxVideoBytes, &VideoBuffer, &VideoSize);
                if (EFI_ERROR(Status)) return Status;
                Status = ReadWholeFileLimited(
                  L"BadApple.wav", BADAPPLE_WAV_MAX_BYTES, &WaveBuffer, &WaveFileSize);
                if (EFI_ERROR(Status)) goto BadAppleCleanup;

                if (VideoSize < HeaderSize) { Status = EFI_COMPROMISED_DATA; goto BadAppleCleanup; }
                {
                  CONST UINT8 *Bytes = (CONST UINT8 *)VideoBuffer;
                  if (Bytes[0] != 'B' || Bytes[1] != 'A' ||
                    Bytes[2] != 'P' || Bytes[3] != '1') {
                    Status = EFI_COMPROMISED_DATA;
                  goto BadAppleCleanup;
                    }
                    Width = (UINTN)Bytes[4] | ((UINTN)Bytes[5] << 8);
                    Height = (UINTN)Bytes[6] | ((UINTN)Bytes[7] << 8);
                    Fps = (UINTN)Bytes[8] | ((UINTN)Bytes[9] << 8);
                    FrameCount = (UINT32)Bytes[12] |
                    ((UINT32)Bytes[13] << 8) |
                    ((UINT32)Bytes[14] << 16) |
                    ((UINT32)Bytes[15] << 24);
                }
                if (Width == 0 || Width > 320U || Height == 0 || Height > 180U ||
                  Fps == 0 || Fps > 60U || FrameCount == 0 || FrameCount > 20000U) {
                  Status = EFI_COMPROMISED_DATA;
                goto BadAppleCleanup;
                  }
                  RowBytes = (Width + 7U) / 8U;
                  FrameBytes64 = (UINT64)RowBytes * (UINT64)Height;
                  ExpectedSize = (UINT64)HeaderSize + FrameBytes64 * (UINT64)FrameCount;
                  if (ExpectedSize != (UINT64)VideoSize || FrameBytes64 > (UINT64)(~(UINTN)0)) {
                    Status = EFI_COMPROMISED_DATA;
                    goto BadAppleCleanup;
                  }
                  FrameBytes = (UINTN)FrameBytes64;

                  Status = ParseBadAppleWav(
                    (CONST UINT8 *)WaveBuffer, WaveFileSize,
                                            &WaveData, &WaveBytes, &WaveRate, &WaveStreamFormat);
                  if (EFI_ERROR(Status)) goto BadAppleCleanup;

                  VideoDurationUs = ((UINT64)FrameCount * 1000000ULL) / (UINT64)Fps;
                AudioDurationUs = (((UINT64)WaveBytes / 4ULL) * 1000000ULL) / (UINT64)WaveRate;
                DurationDifference = (VideoDurationUs > AudioDurationUs) ?
                (VideoDurationUs - AudioDurationUs) :
                (AudioDurationUs - VideoDurationUs);
                if (DurationDifference > 250000ULL) {
                  Status = EFI_BAD_BUFFER_SIZE;
                  goto BadAppleCleanup;
                }

                ScreenW = gScreenWidth;
                ScreenH = gScreenHeight;
                if ((UINT64)ScreenW * (UINT64)Height <=
                  (UINT64)ScreenH * (UINT64)Width) {
                  DestW = ScreenW;
                DestH = (UINT32)(((UINT64)ScreenW * (UINT64)Height) / Width);
                  } else {
                    DestH = ScreenH;
                    DestW = (UINT32)(((UINT64)ScreenH * (UINT64)Width) / Height);
                  }
                  if (DestW == 0) DestW = 1;
                  if (DestH == 0) DestH = 1;
                  DestX = (ScreenW - DestW) / 2U;
                DestY = (ScreenH - DestH) / 2U;
                FrameDelayUs = 1000000U / (UINT32)Fps;

                if (HdaPcmToneHasResources()) {
                  Status = HdaStopPcmTone();
                  if (EFI_ERROR(Status)) goto BadAppleCleanup;
                }

                if (!gSoundEnabled) {
                  /* Sound Off must still allow silent fullscreen video playback. */
                  PitFallback = FALSE;
                  Status = EFI_SUCCESS;
                } else {
                  Status = HdaStartBadAppleAudio(
                    WaveData, WaveBytes, WaveRate, WaveStreamFormat,
                    &gBadAppleAudioContext);
                  if (EFI_ERROR(Status)) {
                    /* Keep the video alive and approximate the soundtrack via PIT. */
                    if (gBadAppleAudioContext.Active ||
                      gBadAppleAudioContext.DmaAllocated ||
                      gBadAppleAudioContext.DmaMapped) {
                      (VOID)HdaStopBadAppleAudio(&gBadAppleAudioContext);
                      }
                      PitFallback = TRUE;
                    Status = EFI_SUCCESS;
                  }
                }

                PlaybackStartTsc = read_tsc();
                TscPerFrame = (gTscPerUs != 0) ?
                ((UINT64)gTscPerUs * (UINT64)FrameDelayUs) : 0;

                for (UINT32 FrameIndex = 0;
                     FrameIndex < FrameCount && !StopPlayback; FrameIndex++) {
                  CONST UINT8 *Frame = (CONST UINT8 *)VideoBuffer + HeaderSize +
                  ((UINTN)FrameIndex * FrameBytes);
                DrawRect(0, 0, (INT32)ScreenW, (INT32)ScreenH, RGB(0, 0, 0));

                for (UINT32 Y = 0; Y < DestH; Y++) {
                  UINTN SourceY = (UINTN)(((UINT64)Y * Height) / DestH);
                  CONST UINT8 *SourceRow = Frame + SourceY * RowBytes;
                  UINT32 *DestRow = gBackBuffer +
                  (UINTN)(DestY + Y) * gPixelsPerScanLine + DestX;
                  UINTN SourceX = 0;
                  UINT32 XWholeStep = (UINT32)Width / DestW;
                  UINT32 XRemainder = (UINT32)Width % DestW;
                  UINT32 XAccumulator = 0;
                  for (UINT32 X = 0; X < DestW; X++) {
                    UINT8 Mask = (UINT8)(0x80U >> (SourceX & 7U));
                    BOOLEAN IsWhite = (SourceRow[SourceX >> 3] & Mask) ? TRUE : FALSE;
                    DestRow[X] = IsWhite ? RGB(255, 255, 255) : RGB(0, 0, 0);
                    SourceX += XWholeStep;
                    XAccumulator += XRemainder;
                    if (XAccumulator >= DestW) {
                      XAccumulator -= DestW;
                      SourceX++;
                    }
                  }
                }
                SwapBuffers();

                if (PitFallback) {
                  UINT32 PitFrequency = GetBadApplePitFrameFrequency(
                    WaveData, WaveBytes, WaveRate, (UINT32)Fps, FrameIndex);
                  UINT32 PitDurationMs = (1000U + (UINT32)Fps / 2U) / (UINT32)Fps;
                  if (PitDurationMs == 0) PitDurationMs = 1;
                  PlayTonePit(PitFrequency, PitDurationMs);
                }

                EFI_INPUT_KEY Key;
                while (gST->ConIn->ReadKeyStroke(gST->ConIn, &Key) == EFI_SUCCESS) {
                  if (Key.ScanCode == SCAN_ESC || Key.UnicodeChar == 0x1B) {
                    StopPlayback = TRUE;
                    break;
                  }
                }

                if (!StopPlayback && FrameIndex + 1U < FrameCount) {
                  if (TscPerFrame != 0) {
                    UINT64 Deadline = PlaybackStartTsc +
                    ((UINT64)(FrameIndex + 1U) * TscPerFrame);
                    for (;;) {
                      UINT64 Now = read_tsc();
                      if (Now >= Deadline) break;
                      UINT64 RemainingUs = (Deadline - Now) / gTscPerUs;
                      if (RemainingUs > 1000U)
                        gBS->Stall((UINTN)(RemainingUs - 500U));
                      else
                        gBS->Stall(50U);
                    }
                  } else {
                    gBS->Stall(FrameDelayUs);
                  }
                }
                     }

                     if (!PitFallback) {
                       AudioStopStatus = HdaStopBadAppleAudio(&gBadAppleAudioContext);
                       if (EFI_ERROR(AudioStopStatus)) Status = AudioStopStatus;
                       else Status = EFI_SUCCESS;
                     } else {
                       StopPitSpeaker();
                       Status = EFI_SUCCESS;
                     }
                     DrawRect(0, 0, (INT32)ScreenW, (INT32)ScreenH, RGB(0, 0, 0));
                     SwapBuffers();

                     BadAppleCleanup:
                     if (gBadAppleAudioContext.Active ||
                       gBadAppleAudioContext.DmaAllocated ||
                       gBadAppleAudioContext.DmaMapped) {
                       AudioStopStatus = HdaStopBadAppleAudio(&gBadAppleAudioContext);
                     if (EFI_ERROR(AudioStopStatus) && !EFI_ERROR(Status))
                       Status = AudioStopStatus;
                       }
                       if (WaveBuffer != NULL) gBS->FreePool(WaveBuffer);
                       if (VideoBuffer != NULL) gBS->FreePool(VideoBuffer);
                       return Status;
              }

              STATIC VOID StopPitSpeaker(VOID) {
                io_outb(0x61, io_inb(0x61) & (UINT8)~0x03U);
              }

              STATIC VOID PlayTonePit(UINT32 FreqHz, UINT32 DurationMs) {
                UINT32 Divisor;
                UINT8 State;
                if (FreqHz == 0) { gBS->Stall(DurationMs * 1000U); return; }
                Divisor = 1193182U / FreqHz;
                io_outb(0x43, 0xB6);
                io_outb(0x42, (UINT8)(Divisor & 0xFFU));
                io_outb(0x42, (UINT8)((Divisor >> 8) & 0xFFU));
                State = io_inb(0x61);
                if ((State & 0x03U) != 0x03U) io_outb(0x61, State | 0x03U);
                gBS->Stall(DurationMs * 1000U);
                io_outb(0x61, io_inb(0x61) & (UINT8)~0x03U);
              }

              VOID PlayTone(UINT32 FreqHz, UINT32 DurationMs) {
                EFI_STATUS Status;

                if (DurationMs == 0)
                  return;

                if (FreqHz != 0) {
                  gHdaLastToneFrequency = FreqHz;
                  gHdaLastToneDuration = DurationMs;
                  gHdaLastToneUsedPcm = FALSE;
                  gHdaLastToneUsedPit = FALSE;
                  gHdaLastToneStatus = EFI_NOT_READY;
                }

                if (!gSoundEnabled) {
                  if (FreqHz != 0)
                    gHdaLastToneStatus = EFI_ACCESS_DENIED;
                  gBS->Stall(DurationMs * 1000U);
                  return;
                }

                if (FreqHz == 0) {
                  StopPitSpeaker();
                  (VOID)HdaStopPcmTone();
                  gBS->Stall(DurationMs * 1000U);
                  return;
                }

                /* Bad Apple owns HDA while its synchronized soundtrack is active. */
                if (gBadAppleAudioContext.Active) {
                  gHdaLastToneStatus = EFI_NOT_READY;
                  gBS->Stall(DurationMs * 1000U);
                  return;
                }

                /* Use the same blocking DMA path as the audible boot test. */
                StopPitSpeaker();
                Status = HdaRunSpeakerPcmTone(FreqHz, DurationMs, FALSE);
                gHdaLastToneStatus = Status;
                if (!EFI_ERROR(Status)) {
                  gHdaLastToneUsedPcm = TRUE;
                  return;
                }

                /* Keep the original PC speaker as a fallback if PCM setup fails. */
                gHdaLastToneUsedPit = TRUE;
                PlayTonePit(FreqHz, DurationMs);
              }

              VOID PlayStartupJingle(VOID) {
                PlayTone(523,100); PlayTone(659,100); PlayTone(784,100); PlayTone(1047,300);
              }
              VOID PlayShutdownJingle(VOID) {
                PlayTone(784,120); PlayTone(659,120); PlayTone(523,120); PlayTone(392,300);
              }

              VOID ShowStartupScreen(VOID) {
                INT32 W = (INT32)gScreenWidth;
                INT32 H = (INT32)gScreenHeight;
                INT32 CX = W / 2;
                INT32 CY = H / 2;

                /* Keep the startup screen in the same simple style as the desktop. */
                CONST INT32 TOTAL_FRAMES = 90;
                CONST UINT32 FRAME_US = 1000000 / 30;
                INT32 PanelW = (W > 500) ? 420 : W - 32;
                INT32 PanelH = (H > 240) ? 160 : H - 32;
                INT32 PanelX = CX - PanelW / 2;
                INT32 PanelY = CY - PanelH / 2;
                INT32 BarW = PanelW - 80;
                INT32 BarX = CX - BarW / 2;
                INT32 BarY = PanelY + PanelH - 38;

                for (INT32 Frame = 0; Frame < TOTAL_FRAMES; Frame++) {
                  INT32 Progress = ((Frame + 1) * BarW) / TOTAL_FRAMES;

                  DrawRect(0, 0, W, H, COLOR_DESKTOP);

                  /* A plain window-style panel matching UEFIText's normal windows. */
                  DrawRect(PanelX, PanelY, PanelW, PanelH, COLOR_WIN_BG);
                  DrawRect(PanelX, PanelY, PanelW, 2, COLOR_WIN_BORDER);
                  DrawRect(PanelX, PanelY + PanelH - 2, PanelW, 2, COLOR_WIN_BORDER);
                  DrawRect(PanelX, PanelY, 2, PanelH, COLOR_WIN_BORDER);
                  DrawRect(PanelX + PanelW - 2, PanelY, 2, PanelH, COLOR_WIN_BORDER);
                  DrawRect(PanelX + 2, PanelY + 2, PanelW - 4, 26, COLOR_TITLE_ACTIVE);

                  DrawString(L"UEFIText", PanelX + 12, PanelY + 10, COLOR_TEXT);

                  {
                    CONST CHAR16 *Welcome = L"Welcome to UEFIText";
                    DrawString(Welcome, CX - TextW(Welcome) / 2, PanelY + 52, COLOR_TEXT);
                  }

                  {
                    CONST CHAR16 *Status = L"Starting...";
                    DrawString(Status, CX - TextW(Status) / 2, PanelY + 82,
                               RGB(180, 190, 205));
                  }

                  /* Simple progress indicator; no futuristic effects. */
                  DrawRect(BarX, BarY, BarW, 7, COLOR_TOPBAR_BG);
                  DrawRect(BarX, BarY, Progress, 7, COLOR_TITLE_ACTIVE);

                  SwapBuffers();
                  gBS->Stall(FRAME_US);
                }

                PlayStartupJingle();
              }
              VOID ShowShutdownSequence(BOOLEAN IsReboot) {
                INT32 CenterX = (INT32)gScreenWidth / 2;
                INT32 CenterY = (INT32)gScreenHeight / 2;
                DrawRect(0,0,gScreenWidth,gScreenHeight,RGB(15,23,42));
                DrawString(L"Shutting down...",CenterX-112,CenterY-10,COLOR_TEXT);
                DrawString(L"Doing stuff to close and power off!",CenterX-192,CenterY+10,RGB(148,163,184));
                SwapBuffers();
                gBS->Stall(1200000);
                PlayShutdownJingle();
                UINT32 AmberColor = RGB(245,158,11);
                for (INT32 seconds = 10; seconds >= 0; seconds--) {
                  DrawRect(0,0,gScreenWidth,gScreenHeight,RGB(0,0,0));
                  if (IsReboot) {
                    DrawString(L"Rebooting...",CenterX-56,CenterY-30,AmberColor);
                    DrawString(L"(If slow after reboot, power-cycle)",CenterX-160,CenterY-10,AmberColor);
                  } else {
                    DrawString(L"It is now safe to turn off",CenterX-104,CenterY-30,AmberColor);
                    DrawString(L"Wait 10s before powering back on",CenterX-144,CenterY-10,AmberColor);
                  }
                  CHAR16 TimerMsg[64];
                  if (IsReboot) UnicodeSPrint(TimerMsg,sizeof(TimerMsg),L"Rebooting in %d seconds...",seconds);
                  else          UnicodeSPrint(TimerMsg,sizeof(TimerMsg),L"Powering off in %d seconds...",seconds);
                  DrawString(TimerMsg,CenterX-((INT32)StrLen(TimerMsg)*CharW()/2),CenterY+40,RGB(100,116,139));
                  SwapBuffers();
                  if (seconds > 0) { PlayTone(880,50); gBS->Stall(1000000); }
                  else             { gBS->Stall(1000000); }
                }

                gRT->ResetSystem(IsReboot ? EfiResetCold : EfiResetShutdown,EFI_SUCCESS,0,NULL);
              }

              VOID ShellPrint(IN CONST CHAR16 *Msg) {
                if (gShellLogCount >= 20) {
                  for (UINTN i = 0; i < 19; i++)
                    gBS->CopyMem(gShellLog[i],gShellLog[i+1],80*sizeof(CHAR16));
                  gShellLogCount = 19;
                }
                StrCpyS(gShellLog[gShellLogCount],80,Msg);
                gShellLogCount++;
              }

              VOID TerminalPrint(IN CONST CHAR16 *Text) {
                if (gTermLineCount >= TERM_LINES) {
                  for (UINTN i=0;i<TERM_LINES-1;i++)
                    gBS->CopyMem(gTermBuffer[i],gTermBuffer[i+1],TERM_COLS*sizeof(CHAR16));
                  gTermLineCount = TERM_LINES-1;
                }
                UINTN i=0;
                while (Text[i] != L'\0' && i < TERM_COLS-1) { gTermBuffer[gTermLineCount][i] = Text[i]; i++; }
                gTermBuffer[gTermLineCount][i] = L'\0';
                gTermLineCount++;
              }

              VOID RefreshFileList(VOID) {
                EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *FS=NULL;
                EFI_FILE_PROTOCOL *Root=NULL;
                gFileCount=0;
                if (EFI_ERROR(gBS->LocateProtocol(&gEfiSimpleFileSystemProtocolGuid,NULL,(VOID**)&FS)) ||
                  EFI_ERROR(FS->OpenVolume(FS,&Root))) return;
                UINTN BufferSize=1024;
                EFI_FILE_INFO *FileInfo=NULL;
                if (EFI_ERROR(gBS->AllocatePool(EfiLoaderData,BufferSize,(VOID**)&FileInfo))) {
                  Root->Close(Root); return;
                }
                Root->SetPosition(Root,0);
                while (gFileCount < MAX_FILES) {
                  UINTN ReadSize=BufferSize;
                  if (EFI_ERROR(Root->Read(Root,&ReadSize,FileInfo)) || ReadSize==0) break;
                  if (!(FileInfo->Attribute & EFI_FILE_DIRECTORY)) {
                    UINTN NameLen = StrLen(FileInfo->FileName);
                    if (NameLen > 63) NameLen = 63;
                    gBS->CopyMem(gFileList[gFileCount], FileInfo->FileName,
                                 NameLen * sizeof(CHAR16));
                    gFileList[gFileCount][NameLen] = L'\0';
                    gFileCount++;
                  }
                }
                gBS->FreePool(FileInfo);
                Root->Close(Root);
              }

              STATIC VOID RefreshFileManagerList(VOID) {
                EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *FS = NULL;
                EFI_FILE_PROTOCOL *Root = NULL;
                EFI_FILE_PROTOCOL *Dir = NULL;
                EFI_FILE_INFO *FileInfo = NULL;
                EFI_STATUS Status;

                gFMFileCount = 0;
                gFMSelectedIndex = -1;

                Status = gBS->LocateProtocol(
                  &gEfiSimpleFileSystemProtocolGuid,NULL,(VOID**)&FS);
                if (EFI_ERROR(Status)) return;

                Status = FS->OpenVolume(FS,&Root);
                if (EFI_ERROR(Status)) return;

                Dir = Root;

                /* gFMCurrentPath is relative to the EFI volume root. */
                if (gFMCurrentPath[0] != L'\0') {
                  Status = Root->Open(
                    Root,&Dir,gFMCurrentPath,EFI_FILE_MODE_READ,0);
                  if (EFI_ERROR(Status)) {
                    Root->Close(Root);
                    return;
                  }
                }

                UINTN BufferSize = 1024;
                Status = gBS->AllocatePool(
                  EfiLoaderData,BufferSize,(VOID**)&FileInfo);
                if (EFI_ERROR(Status)) {
                  if (Dir != Root) Dir->Close(Dir);
                  Root->Close(Root);
                  return;
                }

                Dir->SetPosition(Dir,0);

                while (gFMFileCount < MAX_FILES) {
                  UINTN ReadSize = BufferSize;
                  Status = Dir->Read(Dir,&ReadSize,FileInfo);
                  if (EFI_ERROR(Status) || ReadSize == 0) break;

                  if (StrCmp(FileInfo->FileName,L".") != 0 &&
                    StrCmp(FileInfo->FileName,L"..") != 0) {
                    UINTN NameLen = StrLen(FileInfo->FileName);
                  if (NameLen > 255) NameLen = 255;

                  gBS->CopyMem(
                    gFMFileList[gFMFileCount],
                    FileInfo->FileName,
                    NameLen * sizeof(CHAR16));
                  gFMFileList[gFMFileCount][NameLen] = L'\0';

                  gFMFileIsDirectory[gFMFileCount] =
                  (FileInfo->Attribute & EFI_FILE_DIRECTORY) != 0;
                  gFMFileCount++;
                    }
                }

                gBS->FreePool(FileInfo);
                if (Dir != Root) Dir->Close(Dir);
                Root->Close(Root);
              }

              STATIC VOID FMEnterDirectory(UINTN Index) {
                if (Index >= gFMFileCount || !gFMFileIsDirectory[Index])
                  return;

                UINTN PathLen = StrLen(gFMCurrentPath);
                UINTN NameLen = StrLen(gFMFileList[Index]);
                UINTN Separator = (PathLen > 0) ? 1 : 0;

                if (PathLen + Separator + NameLen >= sizeof(gFMCurrentPath) / sizeof(CHAR16))
                  return;

                if (Separator)
                  gFMCurrentPath[PathLen++] = L'\\';

                gBS->CopyMem(
                  &gFMCurrentPath[PathLen],
                  gFMFileList[Index],
                  (NameLen + 1) * sizeof(CHAR16));

                gFMSelectedIndex = -1;
                gFMLastClickIndex = -1;
                gFMListLoaded = FALSE;
              }

              STATIC VOID FMGoUpDirectory(VOID) {
                UINTN Len = StrLen(gFMCurrentPath);
                if (Len == 0) return;

                while (Len > 0 && gFMCurrentPath[Len - 1] != L'\\')
                  Len--;

                if (Len > 0)
                  Len--;

                gFMCurrentPath[Len] = L'\0';
                gFMSelectedIndex = -1;
                gFMLastClickIndex = -1;
                gFMListLoaded = FALSE;
              }

              VOID OpenTextTermEditor(IN CONST CHAR16 *FileName) {
                gInTextTermEditor=TRUE;
                if (StrLen(FileName)>0) {
                  StrCpyS(gTextTermFileName,64,FileName);
                  UINTN ReadSize=sizeof(gTextTermBuffer);
                  if (EFI_ERROR(LoadFileFromFS((CHAR16*)FileName,gTextTermBuffer,&ReadSize))) {
                    gTextTermBuffer[0]=L'\0'; gTextTermLen=0;
                    StrCpyS(gTextTermStatus,64,L"New file created.");
                  } else {
                    gTextTermLen=ReadSize/sizeof(CHAR16);
                    if (gTextTermLen >= MAX_TEXT) gTextTermLen=MAX_TEXT-1;
                    gTextTermBuffer[gTextTermLen]=L'\0';
                    StrCpyS(gTextTermStatus,64,L"File loaded successfully.");
                  }
                } else {
                  StrCpyS(gTextTermFileName,64,L"untitled");
                  gTextTermBuffer[0]=L'\0'; gTextTermLen=0;
                  StrCpyS(gTextTermStatus,64,L"Opened untitled.");
                }
              }

              VOID SaveTextTermFile(VOID) {
                EFI_STATUS Status=SaveFileToFS(gTextTermFileName,gTextTermBuffer,gTextTermLen*sizeof(CHAR16));
                if (!EFI_ERROR(Status))
                  UnicodeSPrint(gTextTermStatus,sizeof(gTextTermStatus),L"Saved to %s!",gTextTermFileName);
                else
                  StrCpyS(gTextTermStatus,64,L"Error saving file!");
              }

              STATIC VOID ShellAmberPoweroff(BOOLEAN IsReboot) {
                gShellCmdBuf[0] = L'\0'; gShellCmdLen = 0;
                for (INT32 sec = 10; sec >= 0; sec--) {
                  DrawRect(0, (INT32)gScreenHeight - 60, (INT32)gScreenWidth, 60, RGB(0,0,0));
                  CHAR16 Msg[64];
                  if (IsReboot) UnicodeSPrint(Msg, sizeof(Msg), L"Rebooting in %d seconds...", sec);
                  else          UnicodeSPrint(Msg, sizeof(Msg), L"Powering off in %d seconds...", sec);
                  DrawString(Msg, 10, (INT32)gScreenHeight - 46, RGB(245,158,11));
                  if (IsReboot)
                    DrawString(L"(If slow after reboot, power-cycle)", 10, (INT32)gScreenHeight - 26, RGB(245,158,11));
                  else
                    DrawString(L"It is now safe to turn off", 10, (INT32)gScreenHeight - 26, RGB(245,158,11));
                  SwapBuffers();
                  gBS->Stall(1000000);
                }
                gRT->ResetSystem(IsReboot ? EfiResetCold : EfiResetShutdown, EFI_SUCCESS, 0, NULL);
              }

              STATIC VOID RunMatrixRain(VOID) {
                STATIC CONST UINT32 MatrixColors[32] = {
                  RGB(128,0,0),     RGB(170,0,0),     RGB(128,64,0),    RGB(170,85,0),
                  RGB(128,128,0),   RGB(170,170,0),   RGB(0,128,0),     RGB(0,170,0),
                  RGB(0,128,128),   RGB(0,170,170),   RGB(0,0,128),     RGB(0,0,170),
                  RGB(128,0,128),   RGB(170,0,170),   RGB(128,128,128), RGB(192,192,192),
                  RGB(255,0,0),     RGB(255,85,0),    RGB(255,170,0),   RGB(255,255,0),
                  RGB(170,255,0),   RGB(85,255,0),    RGB(0,255,0),     RGB(0,255,85),
                  RGB(0,255,170),   RGB(0,255,255),   RGB(0,170,255),   RGB(0,85,255),
                  RGB(0,0,255),     RGB(85,0,255),    RGB(170,0,255),   RGB(255,0,255)
                };
                INT32 Drops[256];
                UINTN Columns = (UINTN)gScreenWidth / (UINTN)CharW();
                if (Columns > 256) Columns = 256;
                if (Columns == 0) return;

                UINT32 Seed = (UINT32)(gScreenWidth ^ (gScreenHeight << 1) ^ 0xA5C31E27U);
                for (UINTN i = 0; i < Columns; i++)
                  Drops[i] = -(INT32)((i * 17U) % (gScreenHeight + 1U));

                while (TRUE) {
                  DrawRect(0, 0, (INT32)gScreenWidth, (INT32)gScreenHeight, RGB(0,0,0));
                  for (UINTN i = 0; i < Columns; i++) {
                    INT32 X = (INT32)i * CharW();
                    for (INT32 Tail = 0; Tail < 7; Tail++) {
                      INT32 Y = Drops[i] - Tail * (CharH() + 1);
                      if (Y < 0 || Y >= (INT32)gScreenHeight) continue;
                      Seed = Seed * 1664525U + 1013904223U;
                      CHAR16 Glyph = L"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"[Seed % 62U];
                      UINT32 Ink = MatrixColors[Seed % 32U];
                      DrawChar(Glyph, X, Y, Ink);
                    }
                    Seed = Seed * 1664525U + 1013904223U;
                    Drops[i] += CharH() + 1 + (INT32)(Seed % 3U);
                    if (Drops[i] > (INT32)gScreenHeight + 7 * (CharH() + 1))
                      Drops[i] = -(INT32)(Seed % (gScreenHeight + 1U));
                  }
                  DrawString(L"32-COLOR MATRIX RAIN - Press ESC to return", 10, 10, MatrixColors[15]);
                  SwapBuffers();

                  EFI_INPUT_KEY Key;
                  if (gST->ConIn->ReadKeyStroke(gST->ConIn, &Key) == EFI_SUCCESS &&
                    (Key.ScanCode == SCAN_ESC || Key.UnicodeChar == 0x1B))
                    break;
                  gBS->Stall(50000);
                }
                DrawRect(0, 0, (INT32)gScreenWidth, (INT32)gScreenHeight, RGB(0,0,0));
                SwapBuffers();
              }

              STATIC VOID DrawMatrixArtwork(
                INT32 X, INT32 Y, INT32 W, INT32 H,
                CONST INT32 *DropOffsets, UINT32 *Seed
              ) {
                STATIC CONST UINT32 MatrixColors[32] = {
                  RGB(128,0,0), RGB(170,0,0), RGB(128,64,0), RGB(170,85,0),
                  RGB(128,128,0), RGB(170,170,0), RGB(0,128,0), RGB(0,170,0),
                  RGB(0,128,128), RGB(0,170,170), RGB(0,0,128), RGB(0,0,170),
                  RGB(128,0,128), RGB(170,0,170), RGB(128,128,128), RGB(192,192,192),
                  RGB(255,0,0), RGB(255,85,0), RGB(255,170,0), RGB(255,255,0),
                  RGB(170,255,0), RGB(85,255,0), RGB(0,255,0), RGB(0,255,85),
                  RGB(0,255,170), RGB(0,255,255), RGB(0,170,255), RGB(0,85,255),
                  RGB(0,0,255), RGB(85,0,255), RGB(170,0,255), RGB(255,0,255)
                };

                CONST CHAR16 *RainGlyphs =
                L"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";

                INT32 StepX = CharW();
                INT32 StepY = CharH();

                if (W <= 0 || H <= 0 || StepX <= 0 || StepY <= 0)
                  return;

                DrawRect(X,Y,W,H,RGB(0,0,0));

                UINTN MaxCols = (UINTN)(W / StepX);
                UINTN MaxRows = (UINTN)(H / StepY);

                if (MaxCols > MATRIX_ART_WIDTH)
                  MaxCols = MATRIX_ART_WIDTH;

                UINTN DrawCols = MaxCols;
                UINTN DrawRows =
                (DrawCols * MATRIX_ART_HEIGHT + MATRIX_ART_WIDTH / 2)
                / MATRIX_ART_WIDTH;

                if (DrawRows > MaxRows) {
                  DrawRows = MaxRows;
                  DrawCols = (DrawRows * MATRIX_ART_WIDTH) / MATRIX_ART_HEIGHT;
                }

                if (DrawCols == 0 || DrawRows == 0)
                  return;

                INT32 ArtW = (INT32)DrawCols * StepX;
                INT32 ArtH = (INT32)DrawRows * StepY;

                INT32 StartX = X + (W - ArtW) / 2;
                INT32 StartY = Y + (H - ArtH) / 2;

                /* Draw the falling Matrix character trails first. */
                for (UINTN Col = 0; Col < DrawCols; Col++) {
                  if (DropOffsets[Col] >= 0)
                    continue;

                  INT32 LeadY = StartY + ArtH + DropOffsets[Col];

                  for (INT32 Tail = 0; Tail < 5; Tail++) {
                    INT32 RainY = LeadY - Tail * StepY;

                    if (RainY < Y || RainY + StepY > Y + H)
                      continue;

                    *Seed = *Seed * 1664525U + 1013904223U;

                    CHAR16 Glyph = RainGlyphs[*Seed % 62U];
                    UINT32 Ink = MatrixColors[(*Seed >> 16) & 31U];

                    if (Tail == 0)
                      Ink = RGB(220,255,220);

                    DrawChar(
                      Glyph,
                      StartX + (INT32)Col * StepX,
                             RainY,
                             Ink
                    );
                  }
                }

                /* Draw the actual artwork columns at their current falling positions. */
                for (UINTN Row = 0; Row < DrawRows; Row++) {
                  UINTN SY0 = (Row * MATRIX_ART_HEIGHT) / DrawRows;
                  UINTN SY1 = ((Row + 1) * MATRIX_ART_HEIGHT) / DrawRows;

                  for (UINTN Col = 0; Col < DrawCols; Col++) {
                    UINTN SX0 = (Col * MATRIX_ART_WIDTH) / DrawCols;
                    UINTN SX1 = ((Col + 1) * MATRIX_ART_WIDTH) / DrawCols;

                    CHAR8 Glyph = ' ';
                    UINTN Shade = 0;

                    for (UINTN SY = SY0; SY < SY1; SY++) {
                      for (UINTN SX = SX0; SX < SX1; SX++) {
                        CHAR8 Candidate = gMatrixArt[SY][SX];
                        UINTN CandidateShade = 0;

                        switch (Candidate) {
                          case '.': CandidateShade = 16; break;
                          case ':': CandidateShade = 18; break;
                          case '-': CandidateShade = 20; break;
                          case '=': CandidateShade = 22; break;
                          case '+': CandidateShade = 24; break;
                          case '*': CandidateShade = 26; break;
                          case '#': CandidateShade = 28; break;
                          case '%': CandidateShade = 30; break;
                          case '@': CandidateShade = 31; break;
                          default: continue;
                        }

                        if (CandidateShade > Shade) {
                          Shade = CandidateShade;
                          Glyph = Candidate;
                        }
                      }
                    }

                    if (Glyph == ' ')
                      continue;

                    UINTN Hue = (SX0 * 16U) / MATRIX_ART_WIDTH;
                    UINT32 Ink = MatrixColors[(Shade + Hue) & 31U];

                    DrawChar(
                      (CHAR16)(UINT8)Glyph,
                             StartX + (INT32)Col * StepX,
                             StartY + (INT32)Row * StepY + DropOffsets[Col],
                             Ink // u rsrsrsrsrsrsrsrsrrs :D:D:D:D:D:d
                    );
                  }
                }
              }

              STATIC UINT32 MatrixArtworkRandom(IN OUT UINT32 *State) {
                UINT32 Value = *State;

                if (Value == 0)
                  Value = 0x6D2B79F5U;

                /* Xorshift32: produce a new randomized value on every call. */
                Value ^= Value << 13;
                Value ^= Value >> 17;
                Value ^= Value << 5;
                *State = Value;
                return Value;
              }

              STATIC VOID RunMatrixArtwork(VOID) {
                typedef struct {
                  INT32 X, Y;
                  INT32 VelocityX, VelocityY;
                  CHAR16 Glyph;
                  UINT32 Color;
                  BOOLEAN Active;
                  BOOLEAN Landed;
                } MATRIX_ART_PARTICLE;

                STATIC CONST UINT32 MatrixColors[32] = {
                  RGB(128,0,0), RGB(170,0,0), RGB(128,64,0), RGB(170,85,0),
                  RGB(128,128,0), RGB(170,170,0), RGB(0,128,0), RGB(0,170,0),
                  RGB(0,128,128), RGB(0,170,170), RGB(0,0,128), RGB(0,0,170),
                  RGB(128,0,128), RGB(170,0,170), RGB(128,128,128), RGB(192,192,192),
                  RGB(255,0,0), RGB(255,85,0), RGB(255,170,0), RGB(255,255,0),
                  RGB(170,255,0), RGB(85,255,0), RGB(0,255,0), RGB(0,255,85),
                  RGB(0,255,170), RGB(0,255,255), RGB(0,170,255), RGB(0,85,255),
                  RGB(0,0,255), RGB(85,0,255), RGB(170,0,255), RGB(255,0,255)
                };

                INT32 DropOffsets[MATRIX_ART_WIDTH];
                INT32 StepX = CharW();
                INT32 StepY = CharH();
                UINT32 Seed =
                (UINT32)(gScreenWidth ^ (gScreenHeight << 1) ^ 0xA5C31E27U);
                UINT64 TscSeed = read_tsc();
                Seed ^= (UINT32)TscSeed ^ (UINT32)(TscSeed >> 32);
                if (Seed == 0)
                  Seed = 0x6D2B79F5U;
                MATRIX_ART_PARTICLE *Particles = NULL;
                UINTN ParticleCount = 0;
                UINTN AliveCount = 0;
                BOOLEAN Cancelled = FALSE;

                if (StepX < 1) StepX = 1;
                if (StepY < 1) StepY = 1;

                UINTN Spread = (UINTN)(gScreenHeight / 2) + (UINTN)StepY;
                if (Spread == 0) Spread = 1;

                /* Each Matrix column starts above the display and falls into the art. */
                for (UINTN I = 0; I < MATRIX_ART_WIDTH; I++) {
                  Seed = Seed * 1664525U + 1013904223U;
                  DropOffsets[I] =
                  -((INT32)gScreenHeight + (INT32)(Seed % Spread));
                }

                while (TRUE) {
                  DrawMatrixArtwork(
                    0, 0,
                    (INT32)gScreenWidth,
                                    (INT32)gScreenHeight,
                                    DropOffsets,
                                    &Seed
                  );
                  SwapBuffers();

                  BOOLEAN AllLanded = TRUE;
                  for (UINTN I = 0; I < MATRIX_ART_WIDTH; I++) {
                    if (DropOffsets[I] < 0) {
                      AllLanded = FALSE;
                      Seed = Seed * 1664525U + 1013904223U;
                      INT32 Speed =
                      StepY + 1 + (INT32)(Seed % (UINT32)(StepY + 1));
                      DropOffsets[I] += Speed;
                      if (DropOffsets[I] > 0)
                        DropOffsets[I] = 0;
                    }
                  }

                  EFI_INPUT_KEY Key;
                  if (gST->ConIn->ReadKeyStroke(gST->ConIn, &Key) == EFI_SUCCESS &&
                    (Key.ScanCode == SCAN_ESC || Key.UnicodeChar == 0x1B)) {
                    Cancelled = TRUE;
                  break;
                    }

                    if (AllLanded)
                      break;

                  gBS->Stall(50000);
                }

                if (Cancelled)
                  goto MatrixArtworkExit;

                /* Hold the fully assembled artwork on screen for ten seconds. */
                for (UINTN Frame = 0; Frame < 200; Frame++) {
                  DrawMatrixArtwork(
                    0, 0,
                    (INT32)gScreenWidth,
                                    (INT32)gScreenHeight,
                                    DropOffsets,
                                    &Seed
                  );
                  SwapBuffers();

                  EFI_INPUT_KEY Key;
                  if (gST->ConIn->ReadKeyStroke(gST->ConIn, &Key) == EFI_SUCCESS &&
                    (Key.ScanCode == SCAN_ESC || Key.UnicodeChar == 0x1B)) {
                    Cancelled = TRUE;
                  break;
                    }

                    gBS->Stall(50000);
                }

                if (Cancelled)
                  goto MatrixArtworkExit;

                /* Match DrawMatrixArtwork's scaling so every visible art glyph can fall. */
                {
                  UINTN MaxCols = (UINTN)gScreenWidth / (UINTN)StepX;
                  UINTN MaxRows = (UINTN)gScreenHeight / (UINTN)StepY;
                  UINTN DrawCols = MaxCols;
                  UINTN DrawRows;

                  if (DrawCols > MATRIX_ART_WIDTH)
                    DrawCols = MATRIX_ART_WIDTH;

                  DrawRows =
                  (DrawCols * MATRIX_ART_HEIGHT + MATRIX_ART_WIDTH / 2) /
                  MATRIX_ART_WIDTH;

                  if (DrawRows > MaxRows) {
                    DrawRows = MaxRows;
                    DrawCols = (DrawRows * MATRIX_ART_WIDTH) / MATRIX_ART_HEIGHT;
                  }

                  if (DrawCols > 0 && DrawRows > 0) {
                    INT32 ArtW = (INT32)DrawCols * StepX;
                    INT32 ArtH = (INT32)DrawRows * StepY;
                    INT32 StartX = ((INT32)gScreenWidth - ArtW) / 2;
                    INT32 StartY = ((INT32)gScreenHeight - ArtH) / 2;
                    UINTN MaxParticles = DrawCols * DrawRows;

                    if (!EFI_ERROR(gBS->AllocatePool(
                      EfiLoaderData,
                      MaxParticles * sizeof(MATRIX_ART_PARTICLE),
                                                     (VOID **)&Particles))) {
                      for (UINTN Row = 0; Row < DrawRows; Row++) {
                        UINTN SY0 = (Row * MATRIX_ART_HEIGHT) / DrawRows;
                        UINTN SY1 = ((Row + 1) * MATRIX_ART_HEIGHT) / DrawRows;

                        for (UINTN Col = 0; Col < DrawCols; Col++) {
                          UINTN SX0 = (Col * MATRIX_ART_WIDTH) / DrawCols;
                          UINTN SX1 = ((Col + 1) * MATRIX_ART_WIDTH) / DrawCols;
                          CHAR8 Glyph = ' ';
                          UINTN Shade = 0;

                          for (UINTN SY = SY0; SY < SY1; SY++) {
                            for (UINTN SX = SX0; SX < SX1; SX++) {
                              CHAR8 Candidate = gMatrixArt[SY][SX];
                              UINTN CandidateShade = 0;

                              switch (Candidate) {
                                case '.': CandidateShade = 16; break;
                                case ':': CandidateShade = 18; break;
                                case '-': CandidateShade = 20; break;
                                case '=': CandidateShade = 22; break;
                                case '+': CandidateShade = 24; break;
                                case '*': CandidateShade = 26; break;
                                case '#': CandidateShade = 28; break;
                                case '%': CandidateShade = 30; break;
                                case '@': CandidateShade = 31; break;
                                default: continue;
                              }

                              if (CandidateShade > Shade) {
                                Shade = CandidateShade;
                                Glyph = Candidate;
                              }
                            }
                          }

                          if (Glyph == ' ')
                            continue;

                          MATRIX_ART_PARTICLE *P = &Particles[ParticleCount++];
                          UINTN Hue = (SX0 * 16U) / MATRIX_ART_WIDTH;

                          UINT32 RandomX = MatrixArtworkRandom(&Seed);
                          P->VelocityX = (INT32)(RandomX % 11U) - 5;
                          UINT32 RandomY = MatrixArtworkRandom(&Seed);
                          P->VelocityY = (INT32)(RandomY % 5U) - 2;
                          P->X = StartX + (INT32)Col * StepX;
                          P->Y = StartY + (INT32)Row * StepY;
                          P->Glyph = (CHAR16)(UINT8)Glyph;
                          P->Color = MatrixColors[(Shade + Hue) & 31U];
                          P->Active = TRUE;
                          P->Landed = FALSE;
                        }
                      }
                                                     }
                  }
                }

                /* The artwork shatters into symbols that scatter and land on the ground. */
                AliveCount = ParticleCount;
                UINTN LandedCount = 0;
                UINTN PhysicsFrame = 0;
                INT32 GroundY = (INT32)gScreenHeight - StepY;
                INT32 GroundMaxX = (INT32)gScreenWidth - StepX;

                if (GroundY < 0)
                  GroundY = 0;
                if (GroundMaxX < 0)
                  GroundMaxX = 0;

                while (LandedCount < AliveCount && Particles != NULL) {
                  DrawRect(
                    0, 0,
                    (INT32)gScreenWidth,
                           (INT32)gScreenHeight,
                           RGB(0,0,0)
                  );

                  for (UINTN I = 0; I < ParticleCount; I++) {
                    MATRIX_ART_PARTICLE *P = &Particles[I];
                    if (!P->Active)
                      continue;

                    if (P->X >= 0 && P->X < (INT32)gScreenWidth &&
                      P->Y >= 0 && P->Y < (INT32)gScreenHeight) {
                      DrawChar(P->Glyph, P->X, P->Y, P->Color);
                      }

                      if (P->Landed)
                        continue;

                    P->X += P->VelocityX;
                    P->Y += P->VelocityY;

                    /* Gravity pulls every symbol toward the bottom edge. */
                    if (P->VelocityY < 14)
                      P->VelocityY++;

                    /*
                     * Randomly change horizontal direction while airborne. This gives
                     * every symbol its own back-and-forth motion instead of a fixed arc.
                     */
                    UINT32 DriftRoll = MatrixArtworkRandom(&Seed);
                    if ((DriftRoll & 31U) == 0U) {
                      INT32 DriftSpeed = 1 + (INT32)((DriftRoll >> 8) % 5U);
                      P->VelocityX = (DriftRoll & 0x80000000U)
                      ? -DriftSpeed : DriftSpeed;
                    }

                    /* Apply light drag between random direction changes. */
                    if ((PhysicsFrame & 3U) == 0) {
                      if (P->VelocityX > 0) P->VelocityX--;
                      else if (P->VelocityX < 0) P->VelocityX++;
                    }

                    /* Keep every symbol on-screen so it can settle on the ground. */
                    if (P->X < 0) {
                      P->X = 0;
                      P->VelocityX = 0;
                    } else if (P->X > GroundMaxX) {
                      P->X = GroundMaxX;
                      P->VelocityX = 0;
                    }

                    if (P->Y >= GroundY) {
                      P->Y = GroundY;

                      /*
                       * Bounce with gravity and energy loss: falling speed is kinetic
                       * energy; the rebound turns some of it back into height. Each
                       * impact keeps only 60% of the vertical speed, so every bounce
                       * is lower until the symbol finally settles.
                       */
                      if (P->VelocityY >= 4) {
                        P->VelocityY = -(P->VelocityY * 3) / 5;

                        /* Pick a fresh random left/right roll on every ground impact. */
                        UINT32 BounceRoll = MatrixArtworkRandom(&Seed);
                        INT32 BounceSpeed = 1 + (INT32)(BounceRoll % 7U);
                        P->VelocityX = (BounceRoll & 0x80000000U)
                        ? -BounceSpeed : BounceSpeed;
                      } else {
                        P->VelocityX = 0;
                        P->VelocityY = 0;
                        P->Landed = TRUE;
                        LandedCount++;
                      }
                    }
                  }

                  SwapBuffers();

                  EFI_INPUT_KEY Key;
                  if (gST->ConIn->ReadKeyStroke(gST->ConIn, &Key) == EFI_SUCCESS &&
                    (Key.ScanCode == SCAN_ESC || Key.UnicodeChar == 0x1B)) {
                    Cancelled = TRUE;
                  break;
                    }

                    PhysicsFrame++;
                    gBS->Stall(50000);
                }

                /* Let all landed symbols rest along the bottom for five seconds. */
                if (!Cancelled && Particles != NULL) {
                  for (UINTN Frame = 0; Frame < 100; Frame++) {
                    DrawRect(
                      0, 0,
                      (INT32)gScreenWidth,
                             (INT32)gScreenHeight,
                             RGB(0,0,0)
                    );

                    for (UINTN I = 0; I < ParticleCount; I++) {
                      MATRIX_ART_PARTICLE *P = &Particles[I];
                      if (P->Active && P->X >= 0 && P->X < (INT32)gScreenWidth &&
                        P->Y >= 0 && P->Y < (INT32)gScreenHeight) {
                        DrawChar(P->Glyph, P->X, P->Y, P->Color);
                        }
                    }

                    SwapBuffers();

                    EFI_INPUT_KEY Key;
                    if (gST->ConIn->ReadKeyStroke(gST->ConIn, &Key) == EFI_SUCCESS &&
                      (Key.ScanCode == SCAN_ESC || Key.UnicodeChar == 0x1B)) {
                      Cancelled = TRUE;
                    break;
                      }

                      gBS->Stall(50000);
                  }
                }

                /* After resting, the symbols drop below the screen and disappear. */
                if (!Cancelled && Particles != NULL) {
                  AliveCount = ParticleCount;

                  for (UINTN I = 0; I < ParticleCount; I++) {
                    MATRIX_ART_PARTICLE *P = &Particles[I];
                    Seed = Seed * 1664525U + 1013904223U;
                    P->VelocityY = 1 + (INT32)(Seed % 3U);
                    P->VelocityX = 0;
                    P->Landed = FALSE;
                  }

                  PhysicsFrame = 0;
                  while (AliveCount > 0) {
                    DrawRect(
                      0, 0,
                      (INT32)gScreenWidth,
                             (INT32)gScreenHeight,
                             RGB(0,0,0)
                    );

                    for (UINTN I = 0; I < ParticleCount; I++) {
                      MATRIX_ART_PARTICLE *P = &Particles[I];
                      if (!P->Active)
                        continue;

                      if (P->X >= 0 && P->X < (INT32)gScreenWidth &&
                        P->Y >= 0 && P->Y < (INT32)gScreenHeight) {
                        DrawChar(P->Glyph, P->X, P->Y, P->Color);
                        }

                        P->Y += P->VelocityY;
                      if (P->VelocityY < 14)
                        P->VelocityY++;

                      if (P->Y >= (INT32)gScreenHeight) {
                        P->Active = FALSE;
                        AliveCount--;
                      }
                    }

                    SwapBuffers();

                    EFI_INPUT_KEY Key;
                    if (gST->ConIn->ReadKeyStroke(gST->ConIn, &Key) == EFI_SUCCESS &&
                      (Key.ScanCode == SCAN_ESC || Key.UnicodeChar == 0x1B)) {
                      Cancelled = TRUE;
                    break;
                      }

                      PhysicsFrame++;
                      gBS->Stall(50000);
                  }
                }

                if (Particles != NULL) {
                  gBS->FreePool(Particles);
                  Particles = NULL;
                }

                if (!Cancelled)
                  RunMatrixRain();

                MatrixArtworkExit:
                if (Particles != NULL)
                  gBS->FreePool(Particles);

                DrawRect(
                  0, 0,
                  (INT32)gScreenWidth,
                         (INT32)gScreenHeight,
                         RGB(0,0,0)
                );
                SwapBuffers();
              }
              STATIC VOID StartGuiMatrixRain(VOID) {
                INT32 CanvasH = gTextTermWin.H - 42;
                INT32 StepY = CharH() + 1;

                if (CanvasH < 1) CanvasH = 1;
                if (StepY < 1) StepY = 1;

                UINTN Rows = (UINTN)(CanvasH / StepY) + 1;
                if (Rows == 0) Rows = 1;

                gGuiMatrixSeed =
                (UINT32)(gScreenWidth ^ (gScreenHeight << 1) ^ 0xA5C31E27U);

                for (UINTN I = 0; I < GUI_MATRIX_MAX_COLUMNS; I++) {
                  gGuiMatrixDrops[I] =
                  -(INT32)(((I * 17U) % Rows) * (UINTN)StepY);
                }

                gGuiMatrixActive = TRUE;
                gTextTermWin.IsVisible = TRUE;
                gTextTermWin.IsMinimized = FALSE;
                BringToFront(&gTextTermWin);
                gRedrawWindows = TRUE;
              }

              STATIC VOID RenderGuiMatrix(
                INT32 X, INT32 Y, INT32 W, INT32 H
              ) {
                STATIC CONST UINT32 MatrixColors[32] = {
                  RGB(128,0,0), RGB(170,0,0), RGB(128,64,0), RGB(170,85,0),
                  RGB(128,128,0), RGB(170,170,0), RGB(0,128,0), RGB(0,170,0),
                  RGB(0,128,128), RGB(0,170,170), RGB(0,0,128), RGB(0,0,170),
                  RGB(128,0,128), RGB(170,0,170), RGB(128,128,128), RGB(192,192,192),
                  RGB(255,0,0), RGB(255,85,0), RGB(255,170,0), RGB(255,255,0),
                  RGB(170,255,0), RGB(85,255,0), RGB(0,255,0), RGB(0,255,85),
                  RGB(0,255,170), RGB(0,255,255), RGB(0,170,255), RGB(0,85,255),
                  RGB(0,0,255), RGB(85,0,255), RGB(170,0,255), RGB(255,0,255)
                };

                CONST CHAR16 *Glyphs =
                L"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";

                DrawRect(X, Y, W, H, RGB(0,0,0));

                INT32 StepX = CharW();
                INT32 StepY = CharH() + 1;

                if (StepX < 1 || StepY < 1 || W <= 0 || H <= 0)
                  return;

                UINTN Columns = (UINTN)(W / StepX);
                if (Columns > GUI_MATRIX_MAX_COLUMNS)
                  Columns = GUI_MATRIX_MAX_COLUMNS;

                for (UINTN I = 0; I < Columns; I++) {
                  INT32 DrawX = X + (INT32)I * StepX;

                  for (INT32 Tail = 0; Tail < 7; Tail++) {
                    INT32 DrawY = Y + gGuiMatrixDrops[I] - Tail * StepY;

                    if (DrawY < Y || DrawY + CharH() > Y + H)
                      continue;

                    gGuiMatrixSeed =
                    gGuiMatrixSeed * 1664525U + 1013904223U;

                    CHAR16 Glyph = Glyphs[gGuiMatrixSeed % 62U];
                    UINT32 Ink = MatrixColors[gGuiMatrixSeed % 32U];

                    DrawChar(Glyph, DrawX, DrawY, Ink);
                  }

                  gGuiMatrixSeed =
                  gGuiMatrixSeed * 1664525U + 1013904223U;

                  gGuiMatrixDrops[I] += StepY + (INT32)(gGuiMatrixSeed % 3U);

                  if (gGuiMatrixDrops[I] > H + 7 * StepY) {
                    gGuiMatrixDrops[I] =
                    -(INT32)(gGuiMatrixSeed % (UINT32)(H + 1));
                  }
                }

                DrawString(
                  L"MATRIX RAIN - ESC TO STOP",
                  X + 6, Y + 5, MatrixColors[15]
                );
              }

              VOID ExecuteCommandString(IN CONST CHAR16 *Cmd, IN BOOLEAN IsShell) {
                VOID (*PrintFunc)(IN CONST CHAR16*) = IsShell ? ShellPrint : TerminalPrint;
                PrintFunc(Cmd);
                if (StrnCmp(Cmd,L"textterm",8)==0) {
                  CONST CHAR16 *Arg=Cmd+8;
                  while (*Arg==L' ') Arg++;
                  OpenTextTermEditor(Arg);
                  if (!IsShell) {
                    gTextTermWin.IsVisible=TRUE; gTextTermWin.IsMinimized=FALSE;
                    BringToFront(&gTextTermWin);
                    gInShellMode = FALSE;
                  }
                } else if (StrCmp(Cmd,L"gui")==0) {
                  if (IsShell) { gInShellMode=FALSE; gDesktopDirty=TRUE; }
                  else PrintFunc(L"GUI already running.");
                } else if (StrCmp(Cmd,L"poweroff")==0) {
                  if (IsShell) { PrintFunc(L"Powering off..."); ShellAmberPoweroff(FALSE); }
                  else ShowShutdownSequence(FALSE);
                } else if (StrCmp(Cmd,L"matrix")==0) {
                  if (IsShell) {
                    PrintFunc(L"Matrix intro started. Press ESC to skip.");
                    RunMatrixArtwork();
                  } else {
                    StartGuiMatrixRain();
                    PrintFunc(L"GUI Matrix active. Focus Terminal and press ESC to stop.");
                  }
                } else if (StrCmp(Cmd,L"badapple")==0) {
                  PrintFunc(L"Starting Bad Apple video + WAV audio. Press ESC to exit.");
                  EFI_STATUS BadAppleStatus = RunBadAppleFullscreen();
                  if (BadAppleStatus == EFI_NOT_FOUND)
                    PrintFunc(L"BadApple.bap or BadApple.wav is missing from the EFI root.");
                  else if (BadAppleStatus == EFI_UNSUPPORTED)
                    PrintFunc(L"Audio must be PCM, 16-bit stereo, 48 kHz or 44.1 kHz.");
                  else if (BadAppleStatus == EFI_BAD_BUFFER_SIZE)
                    PrintFunc(L"Bad Apple audio/video file is too large or durations differ.");
                  else if (EFI_ERROR(BadAppleStatus))
                    PrintFunc(L"Bad Apple video/audio playback failed.");
                  else
                    PrintFunc(L"Bad Apple playback finished.");
                } else if (StrCmp(Cmd,L"reboot")==0) {
                  if (IsShell) { PrintFunc(L"Rebooting..."); ShellAmberPoweroff(TRUE); }
                  else ShowShutdownSequence(TRUE);
                } else if (StrCmp(Cmd,L"version")==0)  { PrintFunc(L"My UefiText version is v1.0-x64)"); }
                else if (StrCmp(Cmd,L"clear")==0) {
                  if (IsShell) gShellLogCount=0; else gTermLineCount=0;
                } else if (StrCmp(Cmd,L"ls")==0) {
                  RefreshFileList();
                  if (gFileCount==0) PrintFunc(L"No files found.");
                  else for (UINTN i=0;i<gFileCount;i++) PrintFunc(gFileList[i]);
                } else if (StrnCmp(Cmd,L"filemake ",9)==0) {
                  CONST CHAR16 *FileName=Cmd+9;
                  if (StrLen(FileName)>0) {
                    CHAR16 DummyData=L'\0';
                    EFI_STATUS Status=SaveFileToFS((CHAR16*)FileName,&DummyData,0);
                    if (!EFI_ERROR(Status)) { PrintFunc(L"File created successfully."); RefreshFileList(); }
                    else PrintFunc(L"Error: Failed to create file.");
                  } else PrintFunc(L"Usage: filemake <filename>");
                } else if (StrCmp(Cmd,L"help")==0) {
                  gHelpScroll = 0;

                  if (gInShellMode) {
                    gShellHelpActive = TRUE;
                  } else {
                    gHelpWin.IsVisible = TRUE;
                    gHelpWin.IsMinimized = FALSE;
                    BringToFront(&gHelpWin);
                    gRedrawWindows = TRUE;
                  }
                } else {
                  PrintFunc(L"Unknown command. Type 'help'");
                }
              }

              VOID ExecuteShellCommand(VOID) {
                if (gShellCmdLen==0) return;
                ExecuteCommandString(gShellCmdBuf,TRUE);
                gShellCmdBuf[0]=L'\0'; gShellCmdLen=0;
              }

              VOID RenderShellMode(VOID) {
                if (gInTextTermEditor) {
                  DrawRect(0,0,gScreenWidth,gScreenHeight,RGB(0,0,0));
                  CHAR16 Header[128];
                  UnicodeSPrint(Header,sizeof(Header),L"TextTerm Editor - [%s]",gTextTermFileName);
                  DrawString(Header,10,10,RGB(34,197,94));
                  DrawString(L"ESC = save & exit   |   Enter = newline   |   Backspace = delete",10,24,RGB(148,163,184));
                  INT32 CurX=10, CurY=44;
                  for (UINTN i=0;i<gTextTermLen;i++) {
                    if (gTextTermBuffer[i]==L'\n') { CurX=10; CurY+=CharH()+4; continue; }
                    DrawChar(gTextTermBuffer[i],CurX,CurY,COLOR_TEXT);
                    CurX+=CharW();
                    if (CurX+CharW()>=gScreenWidth-10) { CurX=10; CurY+=CharH()+4; }
                  }
                  DrawRect(CurX,CurY,CharW(),CharH()+2,RGB(34,197,94));
                  DrawString(gTextTermStatus,10,gScreenHeight-20,RGB(234,179,8));
                  return;
                }

                if (gShellHelpActive) {
                  DrawRect(0,0,gScreenWidth,gScreenHeight,RGB(0,0,0));

                  DrawString(L"UEFITEXT SHELL HELP",
                             10,10,RGB(34,197,94));
                  DrawString(L"SPACE: next page | BACKSPACE: previous | ESC: return",
                             10,28,RGB(148,163,184));

                  UINTN PageCount =
                  (HELP_LINE_COUNT + SHELL_HELP_LINES_PER_PAGE - 1) /
                  SHELL_HELP_LINES_PER_PAGE;
                  UINTN Page = gHelpScroll / SHELL_HELP_LINES_PER_PAGE;
                  UINTN Start = Page * SHELL_HELP_LINES_PER_PAGE;

                  INT32 LineGap = CharH() + 4;
                  INT32 Y = 62;

                  for (UINTN i = 0;
                       i < SHELL_HELP_LINES_PER_PAGE &&
                       Start + i < HELP_LINE_COUNT;
                  i++) {
                    CONST CHAR16 *Line = gHelpLines[Start + i];

                    if (Line[0] == L'\0') {
                      Y += LineGap;
                      continue;
                    }

                    UINT32 Ink =
                    (Start + i == 0 || Line[0] == L'[')
                    ? RGB(34,197,94)
                    : RGB(241,245,249);

                    DrawString(Line,10,Y,Ink);
                    Y += LineGap;
                  }

                  CHAR16 PageText[48];
                  UnicodeSPrint(PageText,sizeof(PageText),
                                L"Page %u / %u",
                                (UINT32)(Page + 1),
                                (UINT32)PageCount);

                  DrawString(PageText,10,
                             (INT32)gScreenHeight - 22,
                             RGB(34,197,94));
                  return;
                }

                DrawRect(0,0,gScreenWidth,gScreenHeight,RGB(0,0,0));
                DrawString(L"Welcome to the Shell! :>",10,10,RGB(34,197,94));
                DrawString(L"Type 'textterm <file>' for text editor or 'gui' to switch desktop.",10,24,RGB(148,163,184));
                INT32 Y=50;
                for (UINTN i=0;i<gShellLogCount;i++) { DrawString(gShellLog[i],10,Y,RGB(241,245,249)); Y+=14; }
                DrawString(L"> ",10,Y,RGB(34,197,94));
                DrawString(gShellCmdBuf,26,Y,RGB(255,255,255));
                DrawRect(26+(INT32)gShellCmdLen*CharW(),Y,CharW(),CharH()+2,RGB(34,197,94));
              }

              STATIC VOID KeepWindowOnScreen(UEFI_WINDOW *Win) {
                if (!Win || Win->IsMaximized) return;
                INT32 MaxBottom = (INT32)gScreenHeight - TASKBAR_H - 4;
                INT32 MaxRight = (INT32)gScreenWidth - 4;
                if (Win->X < 4) Win->X = 4;
                if (Win->Y < 30) Win->Y = 30;
                if (Win->X + Win->W > MaxRight) Win->X = MaxRight - Win->W;
                if (Win->Y + Win->H > MaxBottom) Win->Y = MaxBottom - Win->H;
                if (Win->X < 4) Win->X = 4;
                if (Win->Y < 30) Win->Y = 30;
              }

              STATIC VOID ResizeTaskManagerToFit(UEFI_WINDOW *Win) {
                if (!Win || Win->IsMaximized) return;
                INT32 NeededHeight = 26 + 36 + 38 + ((INT32)gWindowCount * 15) + 50;
                INT32 MaxHeight = (INT32)gScreenHeight - TASKBAR_H - Win->Y - 4;
                if (NeededHeight > MaxHeight) NeededHeight = MaxHeight;
                if (NeededHeight < 260) NeededHeight = 260;
                Win->H = NeededHeight;
                KeepWindowOnScreen(Win);
              }

              STATIC VOID ResizeFileManagerToFit(UEFI_WINDOW *Win) {
                if (!Win || Win->IsMaximized) return;
                INT32 NeededHeight = 64 + ((INT32)gFMFileCount * 18) + 20;
                if (NeededHeight < 300) NeededHeight = 300;
                INT32 MaxHeight = (INT32)gScreenHeight - TASKBAR_H - Win->Y - 4;
                if (NeededHeight > MaxHeight) NeededHeight = MaxHeight;
                Win->H = NeededHeight;
                KeepWindowOnScreen(Win);
              }

              #define STORE_HEADER_H    36
              #define STORE_ROW_TOP_PAD 46
              #define STORE_ROW_H       34
              #define STORE_BUTTON_H    46

              STATIC VOID StoreResizeWindow(VOID) {
                INT32 NeededH = STORE_HEADER_H + STORE_ROW_TOP_PAD
                + ((INT32)gStoreAppCount * STORE_ROW_H)
                + STORE_BUTTON_H;
                INT32 MaxH = (INT32)gScreenHeight - TASKBAR_H - gStoreWin.Y - 8;
                if (NeededH > MaxH) NeededH = MaxH;
                if (NeededH < 220) NeededH = 220;
                gStoreWin.H = NeededH;
                gStoreWin.OldH = NeededH;
                KeepWindowOnScreen(&gStoreWin);
              }

              VOID BringToFront(UEFI_WINDOW *Win) {
                if (!Win) return;

                /* First, bring the clicked window to the front normally. */
                INT32 Idx = -1;

                for (UINTN I = 0; I < gWindowCount; I++) {
                  if (gWinOrder[I] == Win) {
                    Idx = (INT32)I;
                    break;
                  }
                }

                if (Idx >= 0 && Idx < (INT32)gWindowCount - 1) {
                  for (UINTN I = (UINTN)Idx; I < gWindowCount - 1; I++) {
                    gWinOrder[I] = gWinOrder[I + 1];
                  }

                  gWinOrder[gWindowCount - 1] = Win;
                }

                /*
                 * If another window was selected, move Sandbox
                 * to the bottom. Clicking Sandbox itself leaves
                 * it in the foreground.
                 */
                if (Win != &gSandboxWin) {
                  INT32 SandboxIdx = -1;

                  for (UINTN I = 0; I < gWindowCount; I++) {
                    if (gWinOrder[I] == &gSandboxWin) {
                      SandboxIdx = (INT32)I;
                      break;
                    }
                  }

                  if (SandboxIdx > 0) {
                    UEFI_WINDOW *Sandbox = gWinOrder[SandboxIdx];

                    for (INT32 I = SandboxIdx; I > 0; I--) {
                      gWinOrder[I] = gWinOrder[I - 1];
                    }

                    gWinOrder[0] = Sandbox;
                  }
                }
              }

              VOID ToggleWindowMaximize(UEFI_WINDOW *Win) {
                if (!Win->IsMaximized) {
                  Win->OldX=Win->X; Win->OldY=Win->Y; Win->OldW=Win->W; Win->OldH=Win->H;
                  Win->X=0; Win->Y=26; Win->W=gScreenWidth; Win->H=gScreenHeight-26;
                  Win->IsMaximized=TRUE;
                } else {
                  Win->X=Win->OldX; Win->Y=Win->OldY; Win->W=Win->OldW; Win->H=Win->OldH;
                  Win->IsMaximized=FALSE;
                }
              }

              STATIC BOOLEAN HasCustomChrome(UEFI_WINDOW *Win) {
                if (!Win) return FALSE;
                if (Win == &gNotesWin) return TRUE;
                return FALSE;
              }

              VOID DrawWindowTitleBar(UEFI_WINDOW *Win) {
                if (!Win->IsVisible || Win->IsMinimized) return;
                if (HasCustomChrome(Win)) return;
                INT32 TitleH=26, BtnW=24;
                DrawRect(Win->X,Win->Y+TitleH,Win->W,Win->H-TitleH,COLOR_WIN_BG);
                DrawRect(Win->X,Win->Y,Win->W,TitleH,COLOR_TITLE_ACTIVE);
                DrawString(Win->Title,Win->X+8,Win->Y+7,COLOR_TEXT);
                INT32 CloseX=Win->X+Win->W-BtnW;
                INT32 MaxX=CloseX-BtnW;
                INT32 MinX=MaxX-BtnW;
                DrawButton(MinX,Win->Y,BtnW,TitleH,L"-",COLOR_TOOLBAR_BG,COLOR_TEXT);
                DrawButton(MaxX, Win->Y, BtnW, TitleH, L"", COLOR_TOOLBAR_BG, COLOR_TEXT);
                {
                  INT32 Sx = MaxX + (BtnW - 8) / 2;
                  INT32 Sy = Win->Y + (TitleH - 8) / 2;
                  DrawRect(Sx,     Sy,     8, 1, COLOR_TEXT);
                  DrawRect(Sx,     Sy + 7, 8, 1, COLOR_TEXT);
                  DrawRect(Sx,     Sy,     1, 8, COLOR_TEXT);
                  DrawRect(Sx + 7, Sy,     1, 8, COLOR_TEXT);
                }
                DrawButton(CloseX,Win->Y,BtnW,TitleH,L"X",COLOR_BTN_CLOSE,COLOR_TEXT);
              }

              EFI_STATUS SaveFileToFS(IN CHAR16 *FileName, IN VOID *Buffer, IN UINTN BufferSize) {
                EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *FS = NULL;
                EFI_FILE_PROTOCOL *Root = NULL;
                EFI_FILE_PROTOCOL *File = NULL;
                EFI_STATUS Status;

                if (FileName == NULL || (BufferSize > 0 && Buffer == NULL))
                  return EFI_INVALID_PARAMETER;

                Status = gBS->LocateProtocol(
                  &gEfiSimpleFileSystemProtocolGuid, NULL, (VOID **)&FS);
                if (EFI_ERROR(Status))
                  return Status;

                Status = FS->OpenVolume(FS, &Root);
                if (EFI_ERROR(Status))
                  return Status;

                /* Remove an old file before creating the replacement. */
                Status = Root->Open(
                  Root, &File, FileName,
                  EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0);

                if (!EFI_ERROR(Status)) {
                  Status = File->Delete(File); /* Delete closes the file handle. */
                  File = NULL;
                  if (EFI_ERROR(Status)) {
                    Root->Close(Root);
                    return Status;
                  }
                } else if (Status != EFI_NOT_FOUND) {
                  Root->Close(Root);
                  return Status;
                }

                Status = Root->Open(
                  Root, &File, FileName,
                  EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE,
                  EFI_FILE_ARCHIVE);

                if (!EFI_ERROR(Status)) {
                  if (BufferSize > 0) {
                    UINTN WriteSize = BufferSize;
                    Status = File->Write(File, &WriteSize, Buffer);
                    if (!EFI_ERROR(Status) && WriteSize != BufferSize)
                      Status = EFI_DEVICE_ERROR;
                  }

                  if (!EFI_ERROR(Status))
                    Status = File->Flush(File);

                  EFI_STATUS CloseStatus = File->Close(File);
                  if (!EFI_ERROR(Status) && EFI_ERROR(CloseStatus))
                    Status = CloseStatus;
                }

                Root->Close(Root);
                return Status;
              }

              EFI_STATUS LoadFileFromFS(IN CHAR16 *FileName, IN VOID *Buffer, IN OUT UINTN *BufferSize) {
                EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *FS = NULL;
                EFI_FILE_PROTOCOL *Root = NULL;
                EFI_FILE_PROTOCOL *File = NULL;
                EFI_STATUS Status;

                if (FileName == NULL || BufferSize == NULL ||
                  (*BufferSize > 0 && Buffer == NULL))
                  return EFI_INVALID_PARAMETER;

                Status = gBS->LocateProtocol(
                  &gEfiSimpleFileSystemProtocolGuid, NULL, (VOID **)&FS);
                if (EFI_ERROR(Status))
                  return Status;

                Status = FS->OpenVolume(FS, &Root);
                if (EFI_ERROR(Status))
                  return Status;

                Status = Root->Open(Root, &File, FileName, EFI_FILE_MODE_READ, 0);
                if (!EFI_ERROR(Status)) {
                  UINTN ReadSize = *BufferSize;
                  Status = File->Read(File, &ReadSize, Buffer);
                  *BufferSize = ReadSize;

                  EFI_STATUS CloseStatus = File->Close(File);
                  if (!EFI_ERROR(Status) && EFI_ERROR(CloseStatus))
                    Status = CloseStatus;
                }

                Root->Close(Root);
                return Status;
              }

              VOID FileDialogOpen(FILEDLG_MODE mode, INT32 purpose) {
                RefreshFileList();
                gFileDlgMode = mode;
                gFileDlgSelected = -1;
                gFileDlgName[0] = L'\0';
                gFileDlgNameLen = 0;
                gFileDlgPurpose = purpose;
              }

              STATIC VOID FileDialogSaveCurrent(VOID) {
                if (gFileDlgNameLen == 0) return;
                switch (gFileDlgPurpose) {
                  case FD_P_EDITOR_SAVE:
                    if (!EFI_ERROR(SaveFileToFS(
                      gFileDlgName,
                      gTextBuffer,
                      gTextLen * sizeof(CHAR16)))) {
                      StrCpyS(gTextFileName, 64, gFileDlgName);
                      }
                      break;
                  case FD_P_NOTES_SAVE:  SaveFileToFS(gFileDlgName, gNotesBuffer, gNotesLen * sizeof(CHAR16)); break;
                  case FD_P_PAINT_SAVE:  SaveFileToFS(gFileDlgName, gPaintCanvas, sizeof(gPaintCanvas)); break;
                  case FD_P_IDE_SAVE:    SaveFileToFS(gFileDlgName, gIDEBuffer,   gIDELen * sizeof(CHAR16)); break;
                  case FD_P_OFFICE_DOC_SAVE:   SaveFileToFS(gFileDlgName, gOfficeDocBuf,   gOfficeDocLen * sizeof(CHAR16)); break;
                  case FD_P_OFFICE_SHEET_SAVE: SaveFileToFS(gFileDlgName, gOfficeSheetBuf, gOfficeSheetLen * sizeof(CHAR16)); break;
                  case FD_P_OFFICE_SLIDE_SAVE: SaveFileToFS(gFileDlgName, gOfficeSlideBuf, gOfficeSlideLen * sizeof(CHAR16)); break;
                  case FD_P_B64_SAVE:          SaveFileToFS(gFileDlgName, gB64Output,      gB64OutputLen * sizeof(CHAR16)); break;
                }
                RefreshFileList();
              }

              STATIC VOID FileDialogLoadSelected(VOID) {
                if (gFileDlgSelected < 0 || gFileDlgSelected >= (INT32)gFileCount) return;
                CHAR16 *name = gFileList[gFileDlgSelected];
                switch (gFileDlgPurpose) {
                  case FD_P_EDITOR_LOAD:
                  case FD_P_NOTES_LOAD:
                  case FD_P_TEXTTERM_LOAD:
                  case FD_P_IDE_LOAD:
                  {
                    CHAR16 *dst = gTextBuffer;
                    UINTN  cap = MAX_TEXT;
                    if (gFileDlgPurpose == FD_P_NOTES_LOAD)       { dst = gNotesBuffer; cap = NOTES_MAX_TEXT; }
                    else if (gFileDlgPurpose == FD_P_IDE_LOAD)    { dst = gIDEBuffer; cap = IDE_MAX_TEXT; }
                    else if (gFileDlgPurpose == FD_P_TEXTTERM_LOAD) { dst = gTextTermBuffer; cap = MAX_TEXT; }
                    UINTN ReadSize = cap * sizeof(CHAR16);
                    if (!EFI_ERROR(LoadFileFromFS(name, dst, &ReadSize))) {
                      UINTN n = ReadSize / sizeof(CHAR16);
                      if (n >= cap) n = cap - 1;
                      dst[n] = L'\0';
                      if (gFileDlgPurpose == FD_P_EDITOR_LOAD) {
                        gTextLen = n;
                        StrCpyS(gTextFileName, 64, name);
                        gEditorWin.IsVisible = TRUE;
                        gEditorWin.IsMinimized = FALSE;
                        BringToFront(&gEditorWin);
                      }
                      if (gFileDlgPurpose == FD_P_NOTES_LOAD)    { gNotesLen = n; gNotesWin.IsVisible   = TRUE; gNotesWin.IsMinimized   = FALSE; BringToFront(&gNotesWin);   }
                      if (gFileDlgPurpose == FD_P_IDE_LOAD)      { gIDELen   = n; gMiniIDEWin.IsVisible = TRUE; gMiniIDEWin.IsMinimized = FALSE; BringToFront(&gMiniIDEWin); }
                      if (gFileDlgPurpose == FD_P_TEXTTERM_LOAD) { gTextTermLen = n; StrCpyS(gTextTermFileName, 64, name); gInTextTermEditor = TRUE; gTextTermWin.IsVisible = TRUE; gTextTermWin.IsMinimized = FALSE; gInShellMode = FALSE; BringToFront(&gTextTermWin); }
                    }
                    break;
                  }
                  case FD_P_PAINT_LOAD:
                  case FD_P_IMAGE_LOAD:
                  {
                    UINT32 *Canvas = (gFileDlgPurpose == FD_P_IMAGE_LOAD)
                    ? gImageViewerCanvas : gPaintCanvas;
                    UINTN CanvasBytes = sizeof(gPaintCanvas);
                    gBS->SetMem(Canvas, CanvasBytes, 0);

                    UINTN ReadSize = CanvasBytes;
                    if (!EFI_ERROR(LoadFileFromFS(name, Canvas, &ReadSize))) {
                      if (gFileDlgPurpose == FD_P_PAINT_LOAD) {
                        gPaintWin.IsVisible = TRUE;
                        gPaintWin.IsMinimized = FALSE;
                        BringToFront(&gPaintWin);
                      } else {
                        gImageViewerLoaded = TRUE;
                        StrCpyS(gImageViewerFileName, 64, name);
                        gImageViewerWin.IsVisible = TRUE;
                        gImageViewerWin.IsMinimized = FALSE;
                        BringToFront(&gImageViewerWin);
                      }
                    }
                    break;
                  }
                  case FD_P_HEX_LOAD:
                  {
                    UINTN ReadSize = HEX_MAX_DUMP;
                    if (!EFI_ERROR(LoadFileFromFS(name, gHexData, &ReadSize))) {
                      gHexLen = ReadSize;
                      StrCpyS(gHexFileName, 64, name);
                      gHexScroll = 0;
                      gHexWin.IsVisible = TRUE; gHexWin.IsMinimized = FALSE;
                      BringToFront(&gHexWin);
                    }
                    break;
                  }
                  case FD_P_OFFICE_DOC_LOAD:
                  case FD_P_OFFICE_SHEET_LOAD:
                  case FD_P_OFFICE_SLIDE_LOAD:
                  {
                    CHAR16 *dst = gOfficeDocBuf;
                    UINTN  cap = OFFICE_DOC_MAX;
                    if (gFileDlgPurpose == FD_P_OFFICE_SHEET_LOAD) { dst = gOfficeSheetBuf; cap = OFFICE_SHEET_MAX; }
                    if (gFileDlgPurpose == FD_P_OFFICE_SLIDE_LOAD) { dst = gOfficeSlideBuf; cap = OFFICE_SLIDE_MAX; }
                    UINTN ReadSize = cap * sizeof(CHAR16);
                    if (!EFI_ERROR(LoadFileFromFS(name, dst, &ReadSize))) {
                      UINTN n = ReadSize / sizeof(CHAR16);
                      if (n >= cap) n = cap - 1;
                      dst[n] = L'\0';
                      if (gFileDlgPurpose == FD_P_OFFICE_DOC_LOAD)   gOfficeDocLen   = n;
                      if (gFileDlgPurpose == FD_P_OFFICE_SHEET_LOAD) gOfficeSheetLen = n;
                      if (gFileDlgPurpose == FD_P_OFFICE_SLIDE_LOAD) gOfficeSlideLen = n;
                    }
                    break;
                  }
                  case FD_P_SELECT_ONLY:
                    StrCpyS(gFileDlgName, 64, name);
                    break;
                }
              }

              VOID FileDialogRender(VOID) {
                if (gFileDlgMode == FILEDLG_NONE) return;
                INT32 W = 560, H = 400;
                INT32 X = ((INT32)gScreenWidth - W) / 2;
                INT32 Y = ((INT32)gScreenHeight - H) / 2;

                ResetClip();
                SetClip(X, Y, W, H);
                DrawRect(X, Y, W, H, COLOR_WIN_BG);
                DrawRect(X, Y, W, 26, COLOR_TITLE_ACTIVE);
                DrawString(gFileDlgMode == FILEDLG_OPEN ? L"Open File" : L"Save File",
                           X + 8, Y + 8, COLOR_TEXT);

                INT32 LY = Y + 34;
                INT32 LH = H - 34 - 60;
                DrawRect(X + 8, LY, W - 16, LH, COLOR_CANVAS);
                for (UINTN i = 0, ry = LY + 6; i < gFileCount && ry + 16 < (UINTN)(LY + LH); i++, ry += 18) {
                  UINT32 bg = (gFileDlgSelected == (INT32)i) ? COLOR_TITLE_ACTIVE : COLOR_TOOLBAR_BG;
                  DrawRect(X + 12, ry, W - 24, 17, bg);
                  DrawString(gFileList[i], X + 16, ry + 4, COLOR_TEXT);
                }

                if (gFileDlgMode == FILEDLG_SAVE) {
                  DrawString(L"Name:", X + 8, Y + H - 54, COLOR_TEXT);
                  DrawRect(X + 60, Y + H - 58, W - 200, 22, COLOR_CANVAS);
                  DrawString(gFileDlgName, X + 64, Y + H - 54, COLOR_TEXT);
                  DrawRect(X + 64 + (INT32)gFileDlgNameLen * CharW(), Y + H - 54, CharW(), CharH() + 2, COLOR_CURSOR);
                }

                DrawButton(X + W - 190, Y + H - 34, 85, 26, L"OK", NEW_APP_COLOR_GOOD, COLOR_TEXT);
                DrawButton(X + W - 100, Y + H - 34, 85, 26, L"Cancel", COLOR_BTN_CLOSE, COLOR_TEXT);
                ResetClip();
              }

              BOOLEAN FileDialogHandleInput(BOOLEAN Click, BOOLEAN LastClick) {
                if (gFileDlgMode == FILEDLG_NONE) return FALSE;

                INT32 W = 560, H = 400;
                INT32 X = ((INT32)gScreenWidth - W) / 2;
                INT32 Y = ((INT32)gScreenHeight - H) / 2;

                EFI_INPUT_KEY Key;
                if (gST->ConIn->ReadKeyStroke(gST->ConIn, &Key) == EFI_SUCCESS) {
                  if (Key.ScanCode == SCAN_ESC) { gFileDlgMode = FILEDLG_NONE; return TRUE; }
                  if (gFileDlgMode == FILEDLG_SAVE) {
                    if (Key.UnicodeChar == 0x0D || Key.UnicodeChar == 0x0A) {
                      FileDialogSaveCurrent();
                      gFileDlgMode = FILEDLG_NONE;
                      return TRUE;
                    } else if (Key.UnicodeChar == 0x08) {
                      if (gFileDlgNameLen > 0) { gFileDlgName[--gFileDlgNameLen] = L'\0'; }
                    } else if (Key.UnicodeChar >= 0x20 && Key.UnicodeChar <= 0x7E && gFileDlgNameLen < 63) {
                      gFileDlgName[gFileDlgNameLen++] = Key.UnicodeChar;
                      gFileDlgName[gFileDlgNameLen] = L'\0';
                    }
                    return TRUE;
                  }
                }

                if (!Click || LastClick) return TRUE;

                INT32 LY = Y + 34;
                INT32 LH = H - 34 - 60;
                for (UINTN i = 0, ry = LY + 6; i < gFileCount && ry + 16 < (UINTN)(LY + LH); i++, ry += 18) {
                  if (IsInRect(gMouseX, gMouseY, X + 12, ry, W - 24, 17)) {
                    gFileDlgSelected = (INT32)i;
                    if (gFileDlgMode == FILEDLG_SAVE) {
                      StrCpyS(gFileDlgName, 64, gFileList[i]);
                      gFileDlgNameLen = StrLen(gFileDlgName);
                    }
                    return TRUE;
                  }
                }

                if (IsInRect(gMouseX, gMouseY, X + W - 190, Y + H - 34, 85, 26)) {
                  if (gFileDlgMode == FILEDLG_SAVE) FileDialogSaveCurrent();
                  else FileDialogLoadSelected();
                  gFileDlgMode = FILEDLG_NONE;
                  return TRUE;
                }
                if (IsInRect(gMouseX, gMouseY, X + W - 100, Y + H - 34, 85, 26)) {
                  gFileDlgMode = FILEDLG_NONE;
                  return TRUE;
                }
                return TRUE;
              }


              STATIC VOID ResetDefaults(VOID) {
                gThemeDesktop     = RGB(30, 41, 59);
                gThemeTopbarBg    = RGB(15, 23, 42);
                gThemeWinBg       = RGB(51, 65, 85);
                gThemeWinBorder   = RGB(100, 116, 139);
                gThemeCanvas      = RGB(15, 15, 15);
                gThemeTitleActive = RGB(37, 99, 235);
                gThemeBtnClose    = RGB(225, 29, 72);
                gThemeText        = RGB(241, 245, 249);
                gThemeCursor      = RGB(59, 130, 246);
                gThemeToolbarBg   = RGB(30, 58, 138);
                gThemeMenuBg      = RGB(30, 41, 59);
                gThemeMinimapBg   = RGB(20, 25, 35);
                gFrameDelayUs     = 33333;
                gFontScale        = 1;
                gSoundEnabled     = TRUE;
                gWallpaperMode    = 0;
                gWallpaperAnimate = FALSE;
                gWallpaperPhase   = 0;
                gWallpaperColor1  = RGB(30,41,59);
                gWallpaperColor2  = RGB(15,23,42);
                gWallpaperCacheDirty = TRUE;
                gDesktopDirty = TRUE;
              }

              STATIC VOID ApplyThemePreset(UINTN which) {
                switch (which) {
                  case 0: /* Slate */
                    gThemeDesktop = RGB(30,41,59);  gThemeTopbarBg = RGB(15,23,42);
                    gThemeWinBg = RGB(51,65,85);    gThemeWinBorder = RGB(100,116,139);
                    gThemeTitleActive = RGB(37,99,235); gThemeBtnClose = RGB(225,29,72);
                    gThemeText = RGB(241,245,249);  gThemeCursor = RGB(59,130,246);
                    gThemeToolbarBg = RGB(30,58,138); gThemeMenuBg = RGB(30,41,59);
                    gThemeMinimapBg = RGB(20,25,35);
                    break;
                  case 1: /* Nord */
                    gThemeDesktop = RGB(46,52,64);  gThemeTopbarBg = RGB(35,39,48);
                    gThemeWinBg = RGB(59,66,82);    gThemeWinBorder = RGB(76,86,106);
                    gThemeTitleActive = RGB(94,129,172); gThemeBtnClose = RGB(191,97,106);
                    gThemeText = RGB(236,239,244);  gThemeCursor = RGB(136,192,208);
                    gThemeToolbarBg = RGB(76,86,106); gThemeMenuBg = RGB(59,66,82);
                    gThemeMinimapBg = RGB(35,39,48);
                    break;
                  case 2: /* Dracula */
                    gThemeDesktop = RGB(40,42,54);  gThemeTopbarBg = RGB(30,31,41);
                    gThemeWinBg = RGB(68,71,90);    gThemeWinBorder = RGB(98,114,164);
                    gThemeTitleActive = RGB(189,147,249); gThemeBtnClose = RGB(255,85,85);
                    gThemeText = RGB(248,248,242);  gThemeCursor = RGB(139,233,253);
                    gThemeToolbarBg = RGB(68,71,90); gThemeMenuBg = RGB(40,42,54);
                    gThemeMinimapBg = RGB(30,31,41);
                    break;
                  case 3: /* Paper */
                    gThemeDesktop = RGB(238,232,213); gThemeTopbarBg = RGB(253,246,227);
                    gThemeWinBg = RGB(238,232,213);   gThemeWinBorder = RGB(147,161,161);
                    gThemeTitleActive = RGB(38,139,210); gThemeBtnClose = RGB(220,50,47);
                    gThemeText = RGB(7,54,66);        gThemeCursor = RGB(42,161,152);
                    gThemeToolbarBg = RGB(238,232,213); gThemeMenuBg = RGB(253,246,227);
                    gThemeMinimapBg = RGB(238,232,213);
                    break;
                  case 4: /* BeOS */
                    gThemeDesktop = RGB(0,128,128);    gThemeTopbarBg = RGB(216,216,216);
                    gThemeWinBg = RGB(232,232,232);    gThemeWinBorder = RGB(64,64,64);
                    gThemeTitleActive = RGB(0,96,160); gThemeBtnClose = RGB(192,48,48);
                    gThemeText = RGB(24,24,24);        gThemeCursor = RGB(0,96,160);
                    gThemeToolbarBg = RGB(200,200,200); gThemeMenuBg = RGB(224,224,224);
                    gThemeMinimapBg = RGB(208,208,208);
                    break;
                }
                /* Canvas contrast: light text gets dark canvas, dark text gets light canvas. */
                if (gThemeText > 0x800000) gThemeCanvas = RGB(15,15,15);
                else                       gThemeCanvas = RGB(250,248,240);
                gWallpaperCacheDirty = TRUE;
                gDesktopDirty = TRUE;
              }

              VOID ExecuteFindReplace(VOID) {
                if (gFindLen==0 || gTextLen==0) return;
                CHAR16 NewText[MAX_TEXT];
                UINTN NewLen=0;
                for (UINTN i=0;i<gTextLen;) {
                  BOOLEAN Match=(i+gFindLen<=gTextLen);
                  for (UINTN j=0;Match && j<gFindLen;j++) if (gTextBuffer[i+j]!=gFindBuf[j]) Match=FALSE;
                  if (Match) {
                    for (UINTN j=0;j<gReplaceLen && NewLen<MAX_TEXT-1;j++) NewText[NewLen++]=gReplaceBuf[j];
                    i+=gFindLen;
                  } else if (NewLen<MAX_TEXT-1) NewText[NewLen++]=gTextBuffer[i++];
                  else i++;
                }
                NewText[NewLen]=L'\0';
                gTextLen=NewLen;
                gBS->CopyMem(gTextBuffer,NewText,(gTextLen+1)*sizeof(CHAR16));
              }

              VOID ResetSnakeGame(VOID) {
                gSnakeLength=3;
                gSnakeBody[0].X=5; gSnakeBody[0].Y=5;
                gSnakeBody[1].X=4; gSnakeBody[1].Y=5;
                gSnakeBody[2].X=3; gSnakeBody[2].Y=5;
                gSnakeDirX=1; gSnakeDirY=0;
                gSnakeFood.X=12; gSnakeFood.Y=8;
                gSnakeGameOver=FALSE; gSnakeScore=0;
              }

              VOID UpdateSnakeGame(VOID) {
                if (gSnakeGameOver) return;
                POINT NewHead={gSnakeBody[0].X+gSnakeDirX,gSnakeBody[0].Y+gSnakeDirY};
                if (NewHead.X<0 || NewHead.X>=SNAKE_GRID_W || NewHead.Y<0 || NewHead.Y>=SNAKE_GRID_H) { gSnakeGameOver=TRUE; return; }
                for (UINTN i=0;i<gSnakeLength;i++)
                  if (gSnakeBody[i].X==NewHead.X && gSnakeBody[i].Y==NewHead.Y) { gSnakeGameOver=TRUE; return; }
                  for (UINTN i=gSnakeLength;i>0;i--) gSnakeBody[i]=gSnakeBody[i-1];
                  gSnakeBody[0]=NewHead;
                if (NewHead.X==gSnakeFood.X && NewHead.Y==gSnakeFood.Y) {
                  if (gSnakeLength<SNAKE_MAX_LEN-1) gSnakeLength++;
                  gSnakeScore+=10;
                  gSnakeFood.X=(INT32)((gSnakeTick*7)%SNAKE_GRID_W);
                  gSnakeFood.Y=(INT32)((gSnakeTick*11)%SNAKE_GRID_H);
                }
              }

              VOID RenderSnake(UEFI_WINDOW *Win) {
                DrawWindowTitleBar(Win);
                INT32 CanvasX=Win->X+12,CanvasY=Win->Y+34;
                CHAR16 ScoreBuf[32];
                UnicodeSPrint(ScoreBuf,sizeof(ScoreBuf),L"Score: %d",gSnakeScore);
                DrawString(ScoreBuf,CanvasX,CanvasY,COLOR_TEXT);
                INT32 BoardX=CanvasX,BoardY=CanvasY+16;
                DrawRect(BoardX-2,BoardY-2,(SNAKE_GRID_W*SNAKE_CELL_SZ)+4,(SNAKE_GRID_H*SNAKE_CELL_SZ)+4,COLOR_WIN_BORDER);
                DrawRect(BoardX,BoardY,SNAKE_GRID_W*SNAKE_CELL_SZ,SNAKE_GRID_H*SNAKE_CELL_SZ,COLOR_CANVAS);
                DrawRect(BoardX+(gSnakeFood.X*SNAKE_CELL_SZ)+1,BoardY+(gSnakeFood.Y*SNAKE_CELL_SZ)+1,
                         SNAKE_CELL_SZ-2,SNAKE_CELL_SZ-2,RGB(225,29,72));
                for (UINTN i=0;i<gSnakeLength;i++) {
                  UINT32 SnakeColor=(i==0)?RGB(34,197,94):RGB(134,239,172);
                  DrawRect(BoardX+(gSnakeBody[i].X*SNAKE_CELL_SZ)+1,BoardY+(gSnakeBody[i].Y*SNAKE_CELL_SZ)+1,
                           SNAKE_CELL_SZ-2,SNAKE_CELL_SZ-2,SnakeColor);
                }
                if (gSnakeGameOver) DrawString(L"GAME OVER! Press Reset",BoardX+10,BoardY+80,RGB(255,75,70));
                DrawButton(CanvasX,BoardY+(SNAKE_GRID_H*SNAKE_CELL_SZ)+10,80,22,L"Reset",COLOR_TITLE_ACTIVE,COLOR_TEXT);
                DrawString(L"Controls: Arrow Keys",CanvasX+90,BoardY+(SNAKE_GRID_H*SNAKE_CELL_SZ)+16,COLOR_TEXT);
              }

              BOOLEAN InputSnake(UEFI_WINDOW *Win,INT32 MX,INT32 MY,BOOLEAN Click,BOOLEAN Last) {
                INT32 CanvasX=Win->X+12,CanvasY=Win->Y+34;
                INT32 BoardY=CanvasY+16;
                if (Click && !Last && IsInRect(MX,MY,CanvasX,BoardY+(SNAKE_GRID_H*SNAKE_CELL_SZ)+10,80,22))
                  ResetSnakeGame();
                return TRUE;
              }

              VOID RenderTextTerm(UEFI_WINDOW *Win) {
                DrawWindowTitleBar(Win);
                INT32 CanvasX=Win->X+8,CanvasY=Win->Y+34;
                INT32 CanvasW=Win->W-16,CanvasH=Win->H-42;
                DrawRect(CanvasX,CanvasY,CanvasW,CanvasH,COLOR_CANVAS);

                if (gGuiMatrixActive && !gInTextTermEditor) {
                  RenderGuiMatrix(CanvasX,CanvasY,CanvasW,CanvasH);
                  return;
                }

                if (gInTextTermEditor) {
                  CHAR16 Header[128];
                  UnicodeSPrint(Header,sizeof(Header),L"TextTerm Editor - [%s]",gTextTermFileName);
                  DrawString(Header,CanvasX+8,CanvasY+6,RGB(34,197,94));
                  DrawString(L"Press ESC to exit editor | Ctrl+S saving active",CanvasX+8,CanvasY+18,RGB(148,163,184));
                  DrawRect(CanvasX+8,CanvasY+30,CanvasW-16,1,COLOR_WIN_BORDER);
                  INT32 CurX=CanvasX+8,CurY=CanvasY+36;
                  for (UINTN i=0;i<gTextTermLen;i++) {
                    if (gTextTermBuffer[i]==L'\n') { CurX=CanvasX+8; CurY+=CharH()+4; continue; }
                    DrawChar(gTextTermBuffer[i],CurX,CurY,COLOR_TEXT);
                    CurX+=CharW();
                    if (CurX+CharW()>=CanvasX+CanvasW-16) { CurX=CanvasX+8; CurY+=CharH()+4; }
                  }
                  DrawRect(CurX,CurY,CharW(),CharH()+2,RGB(34,197,94));
                  DrawString(gTextTermStatus,CanvasX+8,CanvasY+CanvasH-16,RGB(234,179,8));
                } else {
                  DrawString(L"TextTerm Shell (Type 'textterm <file>' to make and EDIT a file.) ()",CanvasX+8,CanvasY+6,RGB(34,197,94));
                  INT32 CurY=CanvasY+22;
                  for (UINTN i=0;i<gShellLogCount;i++,CurY+=CharH()+4)
                    DrawString(gShellLog[i],CanvasX+8,CurY,RGB(241,245,249));
                  DrawString(L"# ",CanvasX+8,CurY,RGB(34,197,94));
                  DrawString(gShellCmdBuf,CanvasX+24,CurY,RGB(255,255,255));
                  DrawRect(CanvasX+24+(INT32)gShellCmdLen*CharW(),CurY,CharW(),CharH()+2,RGB(34,197,94));
                }
              }

              BOOLEAN InputTextTerm(UEFI_WINDOW *Win,INT32 MX,INT32 MY,BOOLEAN Click,BOOLEAN Last) { return TRUE; }

              VOID RenderDiskUtil(UEFI_WINDOW *Win) {
                DrawWindowTitleBar(Win);
                INT32 CanvasX=Win->X+12,CanvasY=Win->Y+34;
                DrawString(L"Disks tho so good luck :D",CanvasX,CanvasY,COLOR_TEXT);
                DrawString(L"-------------------------",CanvasX,CanvasY+12,COLOR_WIN_BORDER);
                UINTN HandleCount=0;
                EFI_HANDLE *HandleBuffer=NULL;
                EFI_STATUS Status=gBS->LocateHandleBuffer(ByProtocol,&gEfiBlockIoProtocolGuid,NULL,&HandleCount,&HandleBuffer);
                CHAR16 Buf[64];
                UnicodeSPrint(Buf,sizeof(Buf),L"Block Storage Devices: %d",EFI_ERROR(Status)?0:HandleCount);
                DrawString(Buf,CanvasX,CanvasY+30,COLOR_TEXT);
                INT32 ItemY=CanvasY+50;
                if (!EFI_ERROR(Status)) {
                  for (UINTN i=0;i<HandleCount && i<4;i++) {
                    EFI_BLOCK_IO_PROTOCOL *BlockIo=NULL;
                    if (!EFI_ERROR(gBS->HandleProtocol(HandleBuffer[i],&gEfiBlockIoProtocolGuid,(VOID**)&BlockIo))) {
                      UnicodeSPrint(Buf,sizeof(Buf),L"Disk %d: %s, MediaId: %d",i,
                                    BlockIo->Media->RemovableMedia?L"Removable":L"Fixed", BlockIo->Media->MediaId);
                      DrawString(Buf,CanvasX,ItemY,RGB(148,163,184));
                      ItemY+=16;
                      UnicodeSPrint(Buf,sizeof(Buf),L"  BlockSize: %d, LastBlock: %d",
                                    BlockIo->Media->BlockSize,(UINT32)BlockIo->Media->LastBlock);
                      DrawString(Buf,CanvasX,ItemY,RGB(100,116,139));
                      ItemY+=20;
                    }
                  }
                  gBS->FreePool(HandleBuffer);
                }
                UnicodeSPrint(Buf,sizeof(Buf),L"Root FS Files: %d present",gFileCount);
                DrawString(Buf,CanvasX,ItemY,RGB(34,197,94));
              }

              BOOLEAN InputDiskUtil(UEFI_WINDOW *Win,INT32 MX,INT32 MY,BOOLEAN Click,BOOLEAN Last) { return TRUE; }

              VOID RenderCalc(UEFI_WINDOW *Win) {
                DrawWindowTitleBar(Win);
                INT32 CanvasX=Win->X+8,CanvasY=Win->Y+34;
                DrawRect(CanvasX,CanvasY,Win->W-16,30,COLOR_CANVAS);
                DrawString(gCalcDisplay,CanvasX+Win->W-24-TextW(gCalcDisplay),CanvasY+10,COLOR_TEXT);
                CONST CHAR16 *Buttons[]={ L"7",L"8",L"9",L"/",L"4",L"5",L"6",L"*",L"1",L"2",L"3",L"-",L"C",L"0",L"=",L"+" };
                INT32 StartY=CanvasY+40;
                for (INT32 r=0;r<4;r++) for (INT32 c=0;c<4;c++)
                  DrawButton(CanvasX+(c*50),StartY+(r*42),45,38,Buttons[r*4+c],COLOR_TOOLBAR_BG,COLOR_TEXT);
              }

              VOID HandleCalcAction(CONST CHAR16 *Label) {
                if (Label[0]>=L'0' && Label[0]<=L'9') {
                  if (gCalcNewEntry || StrCmp(gCalcDisplay,L"0")==0) {
                    gCalcDisplay[0]=Label[0]; gCalcDisplay[1]=L'\0'; gCalcNewEntry=FALSE;
                  } else if (StrLen(gCalcDisplay)<12) {
                    UINTN len=StrLen(gCalcDisplay);
                    gCalcDisplay[len]=Label[0]; gCalcDisplay[len+1]=L'\0';
                  }
                } else if (Label[0]==L'C') {
                  gCalcDisplay[0]=L'0'; gCalcDisplay[1]=L'\0';
                  gCalcVal1=0; gCalcOp=L'\0'; gCalcNewEntry=TRUE;
                } else if (Label[0]==L'=') {
                  INT32 Val2=(INT32)StrDecimalToUintn(gCalcDisplay);
                  INT32 Res=0;
                  if (gCalcOp==L'+') Res=gCalcVal1+Val2;
                  else if (gCalcOp==L'-') Res=gCalcVal1-Val2;
                  else if (gCalcOp==L'*') Res=gCalcVal1*Val2;
                  else if (gCalcOp==L'/') Res=(Val2!=0)?gCalcVal1/Val2:0;
                  else Res=Val2;
                  UnicodeSPrint(gCalcDisplay,sizeof(gCalcDisplay),L"%d",Res);
                  gCalcOp=L'\0'; gCalcNewEntry=TRUE;
                } else {
                  gCalcVal1=(INT32)StrDecimalToUintn(gCalcDisplay);
                  gCalcOp=Label[0]; gCalcNewEntry=TRUE;
                }
              }

              BOOLEAN InputCalc(UEFI_WINDOW *Win,INT32 MX,INT32 MY,BOOLEAN Click,BOOLEAN Last) {
                if (Click && !Last) {
                  INT32 CanvasX=Win->X+8,CanvasY=Win->Y+34,StartY=CanvasY+40;
                  CONST CHAR16 *Buttons[]={ L"7",L"8",L"9",L"/",L"4",L"5",L"6",L"*",L"1",L"2",L"3",L"-",L"C",L"0",L"=",L"+" };
                  for (INT32 r=0;r<4;r++) for (INT32 c=0;c<4;c++)
                    if (IsInRect(MX,MY,CanvasX+(c*50),StartY+(r*42),45,38)) { HandleCalcAction(Buttons[r*4+c]); return TRUE; }
                }
                return TRUE;
              }

              VOID RenderSysInfo(UEFI_WINDOW *Win) {
                DrawWindowTitleBar(Win);
                INT32 CanvasX=Win->X+12,CanvasY=Win->Y+38;
                DrawString(L"About UefiText ;D",CanvasX,CanvasY,COLOR_TEXT);
                DrawString(L"---------------------------------",CanvasX,CanvasY+16,COLOR_WIN_BORDER);
                CHAR16 Buf[64];
                UnicodeSPrint(Buf,sizeof(Buf),L"Screen Res : %dx%d",gScreenWidth,gScreenHeight);
                DrawString(Buf,CanvasX,CanvasY+36,COLOR_TEXT);
                UnicodeSPrint(Buf,sizeof(Buf),L"Scanline   : %d px",gPixelsPerScanLine);
                DrawString(Buf,CanvasX,CanvasY+54,COLOR_TEXT);
                UnicodeSPrint(Buf,sizeof(Buf),L"Pointer Devs: %d detected",gNumMouseDevices);
                DrawString(Buf,CanvasX,CanvasY+72,COLOR_TEXT);
                DrawString(L"Status : Running Native UEFI",CanvasX,CanvasY+90,RGB(34,197,94));
              }

              BOOLEAN InputSysInfo(UEFI_WINDOW *Win,INT32 MX,INT32 MY,BOOLEAN Click,BOOLEAN Last) { return TRUE; }

              STATIC CHAR16 EditorHlLower(CHAR16 Ch) {
                if (Ch >= L'A' && Ch <= L'Z')
                  return Ch + (L'a' - L'A');
                return Ch;
              }

              STATIC BOOLEAN EditorHlHasExt(CONST CHAR16 *Ext) {
                UINTN NameLen = StrLen(gTextFileName);
                UINTN ExtLen = StrLen(Ext);

                if (NameLen < ExtLen) return FALSE;

                CONST CHAR16 *At = gTextFileName + NameLen - ExtLen;

                while (*At && *Ext) {
                  if (EditorHlLower(*At) != EditorHlLower(*Ext))
                    return FALSE;
                  At++;
                  Ext++;
                }

                return *At == L'\0' && *Ext == L'\0';
              }

              STATIC BOOLEAN EditorHlIsCodeFile(VOID) {
                STATIC CONST CHAR16 *Extensions[] = {
                  L".c", L".h", L".cc", L".cpp", L".cxx",
                  L".hpp", L".hxx", L".py", L".pyw",
                  L".js", L".jsx", L".mjs", L".cjs",
                  L".ts", L".tsx", L".java", L".cs",
                  L".go", L".rs", L".php", L".rb",
                  L".sh", L".bash", L".zsh", L".pl",
                  L".json", L".xml", L".html", L".htm",
                  L".svg", L".css", L".scss", L".sql",
                  L".lua", L".yaml", L".yml", L".toml",
                  L".ini", L".bat", L".cmd", L".ps1",
                  L".swift", L".kt", L".kts", L".dart",
                  L".m", L".mm", L".s", L".asm"
                };

                for (UINTN I = 0;
                     I < sizeof(Extensions) / sizeof(Extensions[0]);
                I++) {
                  if (EditorHlHasExt(Extensions[I]))
                    return TRUE;
                }

                return FALSE;
              }

              STATIC BOOLEAN EditorHlHashComments(VOID) {
                return EditorHlHasExt(L".py")   ||
                EditorHlHasExt(L".pyw")  ||
                EditorHlHasExt(L".sh")   ||
                EditorHlHasExt(L".bash") ||
                EditorHlHasExt(L".zsh")  ||
                EditorHlHasExt(L".rb")   ||
                EditorHlHasExt(L".pl")   ||
                EditorHlHasExt(L".yaml") ||
                EditorHlHasExt(L".yml")  ||
                EditorHlHasExt(L".toml") ||
                EditorHlHasExt(L".ps1");
              }

              STATIC BOOLEAN EditorHlHtmlComments(VOID) {
                return EditorHlHasExt(L".html") ||
                EditorHlHasExt(L".htm")  ||
                EditorHlHasExt(L".xml")  ||
                EditorHlHasExt(L".svg");
              }

              STATIC BOOLEAN EditorHlDashComments(VOID) {
                return EditorHlHasExt(L".sql") ||
                EditorHlHasExt(L".lua");
              }

              STATIC BOOLEAN EditorHlWordEquals(
                CONST CHAR16 *Word,
                CONST CHAR16 *Expected
              ) {
                while (*Word && *Expected) {
                  if (EditorHlLower(*Word) != EditorHlLower(*Expected))
                    return FALSE;

                  Word++;
                  Expected++;
                }

                return *Word == L'\0' && *Expected == L'\0';
              }

              STATIC UINT32 EditorHlWordColor(CONST CHAR16 *Word) {
                STATIC CONST CHAR16 *Keywords[] = {
                  L"if", L"else", L"elif", L"for", L"while", L"do",
                  L"switch", L"case", L"default", L"break", L"continue",
                  L"return", L"try", L"catch", L"finally", L"throw",
                  L"raise", L"except", L"with", L"as", L"pass",
                  L"match", L"async", L"await", L"yield", L"lambda",
                  L"def", L"class", L"function", L"func", L"fn",
                  L"let", L"var", L"const", L"static", L"extern",
                  L"public", L"private", L"protected", L"internal",
                  L"virtual", L"override", L"abstract", L"interface",
                  L"implements", L"extends", L"new", L"delete",
                  L"this", L"self", L"super", L"namespace",
                  L"using", L"import", L"from", L"export",
                  L"package", L"include", L"define", L"pragma",
                  L"typedef", L"struct", L"enum", L"union",
                  L"sizeof", L"typeof", L"instanceof", L"operator",
                  L"template", L"typename", L"where", L"mod",
                  L"pub", L"impl", L"use", L"crate", L"trait",
                  L"select", L"insert", L"update", L"delete",
                  L"create", L"drop", L"alter", L"table",
                  L"from", L"join", L"where", L"group", L"order",
                  L"by", L"having", L"limit", L"values",
                  L"and", L"or", L"not", L"in", L"is",
                  L"window", L"title", L"background", L"text",
                  L"rect", L"circle"
                };

                STATIC CONST CHAR16 *Types[] = {
                  L"void", L"bool", L"boolean", L"char", L"byte",
                  L"short", L"int", L"long", L"float", L"double",
                  L"string", L"object", L"decimal", L"number",
                  L"integer", L"uint8_t", L"uint16_t", L"uint32_t",
                  L"uint64_t", L"int8_t", L"int16_t", L"int32_t",
                  L"int64_t", L"size_t", L"uintptr_t", L"usize",
                  L"isize", L"str", L"string", L"String",
                  L"EFI_STATUS", L"EFI_HANDLE", L"UINT8", L"UINT16",
                  L"UINT32", L"UINT64", L"UINTN", L"INT32",
                  L"BOOLEAN", L"CHAR16", L"VOID"
                };

                STATIC CONST CHAR16 *Constants[] = {
                  L"true", L"false", L"null", L"nullptr",
                  L"undefined", L"none", L"nil", L"nan",
                  L"infinity", L"self"
                };

                STATIC CONST CHAR16 *Markup[] = {
                  L"html", L"head", L"body", L"title", L"meta",
                  L"link", L"script", L"style", L"div", L"span",
                  L"p", L"a", L"img", L"input", L"button",
                  L"form", L"label", L"ul", L"ol", L"li",
                  L"table", L"tr", L"td", L"th", L"section",
                  L"main", L"header", L"footer", L"nav",
                  L"href", L"src", L"alt", L"class", L"id",
                  L"type", L"value", L"name", L"width", L"height"
                };

                for (UINTN I = 0; I < sizeof(Keywords) / sizeof(Keywords[0]); I++) {
                  if (EditorHlWordEquals(Word, Keywords[I]))
                    return RGB(96,165,250);
                }

                for (UINTN I = 0; I < sizeof(Types) / sizeof(Types[0]); I++) {
                  if (EditorHlWordEquals(Word, Types[I]))
                    return RGB(74,222,128);
                }

                for (UINTN I = 0; I < sizeof(Constants) / sizeof(Constants[0]); I++) {
                  if (EditorHlWordEquals(Word, Constants[I]))
                    return RGB(244,114,182);
                }

                for (UINTN I = 0; I < sizeof(Markup) / sizeof(Markup[0]); I++) {
                  if (EditorHlWordEquals(Word, Markup[I]))
                    return RGB(96,165,250);
                }

                return COLOR_TEXT;
              }

              STATIC VOID EditorHlDrawChar(
                CHAR16 Ch,
                UINT32 Color,
                INT32 *X,
                INT32 *Y,
                INT32 CanvasX,
                INT32 CanvasW
              ) {
                DrawChar(Ch, *X, *Y, Color);
                *X += CharW();

                if (gWordWrap && *X + CharW() >= CanvasX + CanvasW - 12) {
                  *X = CanvasX + 6;
                  *Y += CharH() + 4;
                }
              }

              STATIC UINT32 SandboxRandom(VOID) {
                gSandboxRng = gSandboxRng * 1664525u + 1013904223u;
                return gSandboxRng;
              }

              STATIC CONST CHAR16 *SandboxMaterialName(UINT8 Material) {
                switch (Material) {
                  case SB_SAND: return L"Sand";
                  case SB_WATER: return L"Water";
                  case SB_MUD: return L"Mud";
                  case SB_STONE: return L"Stone";
                  case SB_WALL: return L"Wall";
                  case SB_FIRE: return L"Fire";
                  case SB_STEAM: return L"Steam";
                  case SB_SMOKE: return L"Smoke";
                  case SB_OIL: return L"Oil";
                  case SB_LAVA: return L"Lava";
                  case SB_ACID: return L"Acid";
                  case SB_ICE: return L"Ice";
                  case SB_PLANT: return L"Plant";
                  case SB_WOOD: return L"Wood";
                  case SB_COAL: return L"Coal";
                  case SB_SALT: return L"Salt";
                  case SB_SUGAR: return L"Sugar";
                  case SB_GLASS: return L"Glass";
                  case SB_IRON: return L"Iron";
                  case SB_COPPER: return L"Copper";
                  case SB_GOLD: return L"Gold";
                  case SB_OXYGEN: return L"Oxygen";
                  case SB_HYDROGEN: return L"Hydrogen";
                  case SB_NITROGEN: return L"Nitrogen";
                  case SB_CARBON_DIOXIDE: return L"CO2";
                  case SB_HELIUM: return L"Helium";
                  case SB_SULFUR: return L"Sulfur";
                  case SB_CARBON: return L"Carbon";
                  case SB_ASH: return L"Ash";
                  case SB_RUST: return L"Rust";
                  case SB_ALCOHOL: return L"Alcohol";
                  case SB_VINEGAR: return L"Vinegar";
                  case SB_BAKING_SODA: return L"Baking Soda";
                  case SB_LIMESTONE: return L"Limestone";
                  case SB_WAX: return L"Wax";
                  case SB_RUBBER: return L"Rubber";
                  case SB_PLASTIC: return L"Plastic";
                  case SB_BRICK: return L"Brick";
                  case SB_SNOW: return L"Snow";
                  case SB_FOG: return L"Fog";
                  case SB_SPONGE: return L"Sponge";
                  case SB_SEED: return L"Seed";
                  case SB_PAPER: return L"Paper";
                  case SB_CERAMIC: return L"Ceramic";
                  case SB_CLAY: return L"Clay";
                  case SB_BRINE: return L"Brine";
                  case SB_SYRUP: return L"Syrup";
                  case SB_WET_SPONGE: return L"Wet Sponge";
                  case SB_PATINA: return L"Patina";
                  case SB_WET_WOOD: return L"Wet Wood";
                  case SB_PULP: return L"Pulp";
                  case SB_SLURRY: return L"Slurry";
                  case SB_BUBBLES: return L"Bubbles";
                  case SB_SODA_SOLUTION: return L"Soda Solution";
                  case SB_DILUTED_ALCOHOL: return L"Diluted Alcohol";
                  case SB_DILUTED_VINEGAR: return L"Diluted Vinegar";
                  case SB_OIL_SPONGE: return L"Oil Sponge";
                  case SB_MOLTEN_GLASS: return L"Molten Glass";
                  case SB_MOLTEN_IRON: return L"Molten Iron";
                  case SB_MOLTEN_COPPER: return L"Molten Copper";
                  case SB_MOLTEN_GOLD: return L"Molten Gold";
                  case SB_QUICKLIME: return L"Quicklime";
                  case SB_CONFETTI: return L"Confetti";
                  case SB_GLITTER: return L"Glitter";
                  case SB_ASPHALT: return L"Asphalt";
                  case SB_FOAM: return L"Foam";
                  case SB_WET_BRICK: return L"Wet Brick";
                  case SB_MOLTEN_WAX: return L"Molten Wax";
                  case SB_CARAMEL: return L"Caramel";
                  case SB_SULFUR_DIOXIDE: return L"Sulfur Dioxide";
                  case SB_IRON_SULFIDE: return L"Iron Sulfide";
                  case SB_OILY_PAPER: return L"Oily Paper";
                  case SB_OILY_WOOD: return L"Oily Wood";
                  case SB_SYRUP_SPONGE: return L"Syrup Sponge";
                  case SB_DAMAGED_SPONGE: return L"Damaged Sponge";
                  case SB_PLASTIC_FLAKES: return L"Plastic Flakes";
                  case SB_SWOLLEN_RUBBER: return L"Swollen Rubber";
                  case SB_CARBON_MONOXIDE: return L"Carbon Monoxide";
                  case SB_COPPER_OXIDE: return L"Copper Oxide";
                  case SB_HEATER: return L"Heater";
                  case SB_COOLER: return L"Cooler";
                  case SB_LED: return L"LED";
                  case SB_RGB_LED: return L"RGB LED";
                  case SB_BATTERY: return L"Battery";
                  case SB_WIRE: return L"Wire";
                  default: return L"";
                }
              }

              STATIC UINT32 SandboxMaterialColor(UINT8 Material, INT32 X, INT32 Y) {
                switch (Material) {
                  case SB_SAND: return RGB(238,208,105);
                  case SB_WATER: return RGB(48,145,250);
                  case SB_MUD: return RGB(121,85,58);
                  case SB_STONE: return RGB(110,120,135);
                  case SB_WALL: return RGB(175,185,195);
                  case SB_FIRE: return ((X + Y + (gFrameCounter >> 1)) & 1U)
                    ? RGB(255,80,20) : RGB(255,205,35);
                  case SB_STEAM: return RGB(125,225,240);
                  case SB_SMOKE: return RGB(105,110,120);
                  case SB_OIL: return RGB(80,85,35);
                  case SB_LAVA: return ((X + Y + (gFrameCounter >> 1)) & 1U)
                    ? RGB(255,35,0) : RGB(255,135,10);
                  case SB_ACID: return RGB(120,255,30);
                  case SB_ICE: return RGB(155,235,255);
                  case SB_PLANT: return RGB(45,205,75);
                  case SB_WOOD: return RGB(125,78,42);
                  case SB_COAL: return RGB(45,48,54);
                  case SB_SALT: return RGB(235,238,240);
                  case SB_SUGAR: return RGB(245,230,190);
                  case SB_GLASS: return RGB(145,205,220);
                  case SB_IRON: return RGB(135,145,155);
                  case SB_COPPER: return RGB(190,105,65);
                  case SB_GOLD: return RGB(240,195,45);
                  case SB_OXYGEN: return RGB(105,180,255);
                  case SB_HYDROGEN: return RGB(245,245,255);
                  case SB_NITROGEN: return RGB(90,125,210);
                  case SB_CARBON_DIOXIDE: return RGB(150,160,175);
                  case SB_HELIUM: return RGB(225,145,235);
                  case SB_SULFUR: return RGB(245,220,50);
                  case SB_CARBON: return RGB(50,50,55);
                  case SB_ASH: return RGB(120,115,105);
                  case SB_RUST: return RGB(160,75,45);
                  case SB_ALCOHOL: return RGB(185,220,255);
                  case SB_VINEGAR: return RGB(220,220,235);
                  case SB_BAKING_SODA: return RGB(245,245,245);
                  case SB_LIMESTONE: return RGB(205,195,165);
                  case SB_WAX: return RGB(240,220,165);
                  case SB_RUBBER: return RGB(55,55,60);
                  case SB_PLASTIC: return RGB(220,80,160);
                  case SB_BRICK: return RGB(165,75,55);
                  case SB_SNOW: return RGB(245,250,255);
                  case SB_FOG: return RGB(175,190,205);
                  case SB_SPONGE: return RGB(235,190,70);
                  case SB_SEED: return RGB(130,95,45);
                  case SB_PAPER: return RGB(220,210,180);
                  case SB_CERAMIC: return RGB(225,225,215);
                  case SB_CLAY: return RGB(155,95,70);
                  case SB_BRINE: return RGB(75,140,205);
                  case SB_SYRUP: return RGB(190,135,65);
                  case SB_WET_SPONGE: return RGB(70,155,100);
                  case SB_PATINA: return RGB(65,160,130);
                  case SB_WET_WOOD: return RGB(75,55,38);
                  case SB_PULP: return RGB(190,185,155);
                  case SB_SLURRY: return RGB(105,95,82);
                  case SB_BUBBLES: return RGB(155,225,255);
                  case SB_SODA_SOLUTION: return RGB(205,225,235);
                  case SB_DILUTED_ALCOHOL: return RGB(165,205,235);
                  case SB_DILUTED_VINEGAR: return RGB(205,205,220);
                  case SB_OIL_SPONGE: return RGB(105,105,45);
                  case SB_MOLTEN_GLASS: return RGB(100,235,220);
                  case SB_MOLTEN_IRON: return RGB(255,115,55);
                  case SB_MOLTEN_COPPER: return RGB(255,145,85);
                  case SB_MOLTEN_GOLD: return RGB(255,220,75);
                  case SB_QUICKLIME: return RGB(220,215,195);
                  case SB_CONFETTI: return ((X + Y) & 1) ? RGB(245,80,130) : RGB(70,190,245);
                  case SB_GLITTER: return RGB(255,225,95);
                  case SB_ASPHALT: return RGB(55,58,62);
                  case SB_FOAM: return RGB(225,245,250);
                  case SB_WET_BRICK: return RGB(105,55,48);
                  case SB_MOLTEN_WAX: return RGB(255,185,55);
                  case SB_CARAMEL: return RGB(175,95,30);
                  case SB_SULFUR_DIOXIDE: return RGB(195,190,125);
                  case SB_IRON_SULFIDE: return RGB(75,68,62);
                  case SB_OILY_PAPER: return RGB(125,105,65);
                  case SB_OILY_WOOD: return RGB(85,55,30);
                  case SB_SYRUP_SPONGE: return RGB(185,125,45);
                  case SB_DAMAGED_SPONGE: return RGB(105,100,65);
                  case SB_PLASTIC_FLAKES: return RGB(230,105,175);
                  case SB_SWOLLEN_RUBBER: return RGB(85,55,85);
                  case SB_CARBON_MONOXIDE: return RGB(135,145,155);
                  case SB_COPPER_OXIDE: return RGB(55,65,60);
                  case SB_HEATER: return ((gFrameCounter >> 2) & 1U)
                    ? RGB(255,95,35) : RGB(255,175,55);
                  case SB_COOLER: return ((gFrameCounter >> 3) & 1U)
                    ? RGB(55,155,255) : RGB(105,220,255);
                  case SB_LED:
                    if (X >= 0 && X < SANDBOX_GRID_W &&
                      Y >= 0 && Y < SANDBOX_GRID_H &&
                      gSandboxPoweredCells[Y * SANDBOX_GRID_W + X])
                      return RGB(255,245,175);
                    return RGB(95,70,35);
                  case SB_RGB_LED:
                    if (X < 0 || X >= SANDBOX_GRID_W ||
                      Y < 0 || Y >= SANDBOX_GRID_H ||
                      !gSandboxPoweredCells[Y * SANDBOX_GRID_W + X])
                      return RGB(55,60,70);
                    switch ((gFrameCounter >> 2) % 6U) {
                      case 0: return RGB(255,45,45);
                      case 1: return RGB(255,150,35);
                      case 2: return RGB(245,245,45);
                      case 3: return RGB(45,255,90);
                      case 4: return RGB(45,135,255);
                      default: return RGB(190,65,255);
                    }
                      case SB_BATTERY:
                        return (X & 1) ? RGB(185,65,55) : RGB(65,75,85);
                      case SB_WIRE:
                        if (X >= 0 && X < SANDBOX_GRID_W &&
                          Y >= 0 && Y < SANDBOX_GRID_H &&
                          gSandboxPoweredCells[Y * SANDBOX_GRID_W + X])
                          return RGB(255,205,75);
                        return RGB(175,105,55);
                      default: return RGB(255,255,255);
                }
              }

              STATIC VOID SandboxEnsureThermal(VOID) {
                if (gSandboxThermalReady)
                  return;

                for (UINTN I = 0; I < SANDBOX_GRID_W * SANDBOX_GRID_H; I++) {
                  gSandboxTemperature[I] = SANDBOX_AMBIENT_TEMP;
                  gSandboxTemperatureNext[I] = SANDBOX_AMBIENT_TEMP;
                }
                gSandboxThermalReady = TRUE;
              }

              STATIC INT16 SandboxSourceTemperature(UINT8 Material) {
                switch (Material) {
                  case SB_HEATER: return 350;
                  case SB_COOLER: return -40;
                  case SB_FIRE: return 650;
                  case SB_LAVA: return 1600;
                  default: return SANDBOX_AMBIENT_TEMP;
                }
              }

              STATIC UINT32 SandboxTemperatureTint(UINT32 Color, INT16 Temperature) {
                UINT32 R = (Color >> 16) & 0xFFU;
                UINT32 G = (Color >> 8) & 0xFFU;
                UINT32 B = Color & 0xFFU;

                if (Temperature > 45) {
                  UINT32 Amount = (UINT32)(Temperature - 45) / 5U;
                  if (Amount > 115U) Amount = 115U;
                  R = (R * (255U - Amount) + 255U * Amount) / 255U;
                  G = (G * (255U - Amount) + 55U * Amount) / 255U;
                  B = (B * (255U - Amount) + 20U * Amount) / 255U;
                } else if (Temperature < 10) {
                  UINT32 Amount = (UINT32)(10 - Temperature) * 2U;
                  if (Amount > 125U) Amount = 125U;
                  R = (R * (255U - Amount) + 35U * Amount) / 255U;
                  G = (G * (255U - Amount) + 145U * Amount) / 255U;
                  B = (B * (255U - Amount) + 255U * Amount) / 255U;
                }

                return RGB(R, G, B);
              }

              STATIC BOOLEAN SandboxIsPowder(UINT8 Material) {
                return Material == SB_SAND || Material == SB_MUD ||
                Material == SB_COAL || Material == SB_SALT ||
                Material == SB_SUGAR || Material == SB_ASH ||
                Material == SB_CARBON || Material == SB_SNOW ||
                Material == SB_SEED || Material == SB_CLAY ||
                Material == SB_PULP || Material == SB_SLURRY ||
                Material == SB_QUICKLIME || Material == SB_CONFETTI ||
                Material == SB_GLITTER || Material == SB_IRON_SULFIDE ||
                Material == SB_PLASTIC_FLAKES || Material == SB_COPPER_OXIDE;
              }

              STATIC BOOLEAN SandboxIsGas(UINT8 Material) {
                return Material == SB_STEAM || Material == SB_SMOKE ||
                Material == SB_OXYGEN || Material == SB_HYDROGEN ||
                Material == SB_NITROGEN || Material == SB_CARBON_DIOXIDE ||
                Material == SB_HELIUM || Material == SB_FOG ||
                Material == SB_BUBBLES || Material == SB_FOAM ||
                Material == SB_SULFUR_DIOXIDE || Material == SB_CARBON_MONOXIDE;
              }

              STATIC BOOLEAN SandboxIsFuel(UINT8 Material) {
                return Material == SB_WOOD || Material == SB_COAL ||
                Material == SB_OIL || Material == SB_PLANT ||
                Material == SB_ALCOHOL || Material == SB_DILUTED_ALCOHOL ||
                Material == SB_WAX || Material == SB_RUBBER || Material == SB_PLASTIC ||
                Material == SB_ASPHALT ||
                Material == SB_PAPER || Material == SB_CARBON ||
                Material == SB_SULFUR || Material == SB_SUGAR ||
                Material == SB_OILY_PAPER || Material == SB_OILY_WOOD ||
                Material == SB_MOLTEN_WAX;
              }

              STATIC BOOLEAN SandboxHasNeighbor(INT32 X, INT32 Y, UINT8 Wanted) {
                for (INT32 D = 0; D < 4; D++) {
                  INT32 NX = X;
                  INT32 NY = Y;
                  if (D == 0) NX--;
                  else if (D == 1) NX++;
                  else if (D == 2) NY--;
                  else NY++;
                  if (NX < 0 || NX >= SANDBOX_GRID_W ||
                    NY < 0 || NY >= SANDBOX_GRID_H)
                    continue;
                  if (gSandboxCells[NY * SANDBOX_GRID_W + NX] == Wanted)
                    return TRUE;
                }
                return FALSE;
              }

              /* Pair matching keeps two-material reactions readable and symmetric. */
              STATIC BOOLEAN SandboxPairIs(UINT8 A, UINT8 B, UINT8 WantedA, UINT8 WantedB) {
                return (A == WantedA && B == WantedB) ||
                (A == WantedB && B == WantedA);
              }

              /* Simplified, visual sandbox chemistry and physical interactions.
               *   Some late combinations are intentionally playful rather than scientific. */
              STATIC VOID SandboxReactAt(INT32 X, INT32 Y) {
                UINTN I = (UINTN)Y * SANDBOX_GRID_W + X;
                UINT8 Material = gSandboxCells[I];
                for (INT32 D = 0; D < 4; D++) {
                  INT32 NX = X;
                  INT32 NY = Y;
                  if (D == 0) NX--;
                  else if (D == 1) NX++;
                  else if (D == 2) NY--;
                  else NY++;
                  if (NX < 0 || NX >= SANDBOX_GRID_W ||
                    NY < 0 || NY >= SANDBOX_GRID_H)
                    continue;

                  UINTN J = (UINTN)NY * SANDBOX_GRID_W + NX;
                  UINT8 Other = gSandboxCells[J];

                  /* ------------------------------------------------------------
                   * REACTION EXPANSION: heat, cooling, coatings and chemistry.
                   * These products are internal simulation states; the palette
                   * remains at 45 user-selectable elements.
                   * ------------------------------------------------------------ */

                  /* Water soaks into brick; the water is absorbed. */
                  if (SandboxPairIs(Material, Other, SB_WATER, SB_BRICK)) {
                    if (Material == SB_BRICK) {
                      gSandboxCells[I] = SB_WET_BRICK;
                      gSandboxCells[J] = SB_EMPTY;
                    } else {
                      gSandboxCells[J] = SB_WET_BRICK;
                      gSandboxCells[I] = SB_EMPTY;
                    }
                    return;
                  }

                  /* Oil stains porous paper and wood. */
                  if (SandboxPairIs(Material, Other, SB_OIL, SB_PAPER)) {
                    if (Material == SB_PAPER) {
                      gSandboxCells[I] = SB_OILY_PAPER;
                      gSandboxCells[J] = SB_EMPTY;
                    } else {
                      gSandboxCells[J] = SB_OILY_PAPER;
                      gSandboxCells[I] = SB_EMPTY;
                    }
                    return;
                  }
                  if (SandboxPairIs(Material, Other, SB_OIL, SB_WOOD)) {
                    if (Material == SB_WOOD) {
                      gSandboxCells[I] = SB_OILY_WOOD;
                      gSandboxCells[J] = SB_EMPTY;
                    } else {
                      gSandboxCells[J] = SB_OILY_WOOD;
                      gSandboxCells[I] = SB_EMPTY;
                    }
                    return;
                  }

                  /* Heat melts wax; hot syrup and sugar thicken into caramel. */
                  if (SandboxPairIs(Material, Other, SB_FIRE, SB_WAX)) {
                    if (Material == SB_WAX) gSandboxCells[I] = SB_MOLTEN_WAX;
                    else gSandboxCells[J] = SB_MOLTEN_WAX;
                    return;
                  }
                  if (SandboxPairIs(Material, Other, SB_FIRE, SB_SYRUP)) {
                    if (Material == SB_SYRUP) gSandboxCells[I] = SB_CARAMEL;
                    else gSandboxCells[J] = SB_CARAMEL;
                    return;
                  }
                  if (SandboxPairIs(Material, Other, SB_FIRE, SB_SUGAR) &&
                    (SandboxRandom() & 7U) == 0) {
                    if (Material == SB_SUGAR) gSandboxCells[I] = SB_CARAMEL;
                    else gSandboxCells[J] = SB_CARAMEL;
                    return;
                    }
                    if (SandboxPairIs(Material, Other, SB_FIRE, SB_CARAMEL) ||
                      SandboxPairIs(Material, Other, SB_FIRE, SB_MOLTEN_WAX)) {
                      if (Material == SB_CARAMEL || Material == SB_MOLTEN_WAX)
                        gSandboxCells[I] = SB_SMOKE;
                      else
                        gSandboxCells[J] = SB_SMOKE;
                      return;
                      }

                      /* Sulfur burns to sulfur dioxide when oxygen is also nearby. */
                      if (SandboxPairIs(Material, Other, SB_FIRE, SB_SULFUR) &&
                        (SandboxHasNeighbor(X, Y, SB_OXYGEN) ||
                        SandboxHasNeighbor(NX, NY, SB_OXYGEN))) {
                        if (Material == SB_SULFUR) gSandboxCells[I] = SB_SULFUR_DIOXIDE;
                        else gSandboxCells[J] = SB_SULFUR_DIOXIDE;
                        return;
                        }

                        /* Iron and sulfur form iron sulfide when heated. */
                        if (SandboxPairIs(Material, Other, SB_IRON, SB_SULFUR) &&
                          (SandboxHasNeighbor(X, Y, SB_FIRE) ||
                          SandboxHasNeighbor(NX, NY, SB_FIRE))) {
                          if (Material == SB_IRON) {
                            gSandboxCells[I] = SB_IRON_SULFIDE;
                            gSandboxCells[J] = SB_EMPTY;
                          } else {
                            gSandboxCells[J] = SB_IRON_SULFIDE;
                            gSandboxCells[I] = SB_EMPTY;
                          }
                          return;
                          }

                          /* Quicklime absorbs carbon dioxide and becomes limestone again. */
                          if (SandboxPairIs(Material, Other, SB_QUICKLIME, SB_CARBON_DIOXIDE)) {
                            if (Material == SB_QUICKLIME) {
                              gSandboxCells[I] = SB_LIMESTONE;
                              gSandboxCells[J] = SB_EMPTY;
                            } else {
                              gSandboxCells[J] = SB_LIMESTONE;
                              gSandboxCells[I] = SB_EMPTY;
                            }
                            return;
                          }

                          /* Acid removes rust and copper patina in this simplified model. */
                          if (SandboxPairIs(Material, Other, SB_ACID, SB_RUST)) {
                            if (Material == SB_RUST) {
                              gSandboxCells[I] = SB_IRON;
                              gSandboxCells[J] = SB_WATER;
                            } else {
                              gSandboxCells[J] = SB_IRON;
                              gSandboxCells[I] = SB_WATER;
                            }
                            return;
                          }
                          if (SandboxPairIs(Material, Other, SB_ACID, SB_PATINA)) {
                            if (Material == SB_PATINA) {
                              gSandboxCells[I] = SB_COPPER;
                              gSandboxCells[J] = SB_WATER;
                            } else {
                              gSandboxCells[J] = SB_COPPER;
                              gSandboxCells[I] = SB_WATER;
                            }
                            return;
                          }
                          if (SandboxPairIs(Material, Other, SB_ACID, SB_QUICKLIME)) {
                            if (Material == SB_QUICKLIME) {
                              gSandboxCells[I] = SB_STONE;
                              gSandboxCells[J] = SB_WATER;
                            } else {
                              gSandboxCells[J] = SB_STONE;
                              gSandboxCells[I] = SB_WATER;
                            }
                            return;
                          }

                          /* Wet bricks dry beside a flame; brine evaporates into salt. */
                          if (SandboxPairIs(Material, Other, SB_FIRE, SB_WET_BRICK)) {
                            if (Material == SB_WET_BRICK) {
                              gSandboxCells[I] = SB_BRICK;
                              gSandboxCells[J] = SB_STEAM;
                            } else {
                              gSandboxCells[J] = SB_BRICK;
                              gSandboxCells[I] = SB_STEAM;
                            }
                            return;
                          }
                          if (SandboxPairIs(Material, Other, SB_FIRE, SB_BRINE)) {
                            if (Material == SB_BRINE) {
                              gSandboxCells[I] = SB_SALT;
                              gSandboxCells[J] = SB_STEAM;
                            } else {
                              gSandboxCells[J] = SB_SALT;
                              gSandboxCells[I] = SB_STEAM;
                            }
                            return;
                          }

                          /* Cooling solidifies molten wax; water remains separate. */
                          if (SandboxPairIs(Material, Other, SB_MOLTEN_WAX, SB_WATER)) {
                            if (Material == SB_MOLTEN_WAX) gSandboxCells[I] = SB_WAX;
                            else gSandboxCells[J] = SB_WAX;
                            return;
                          }
                          if (SandboxPairIs(Material, Other, SB_MOLTEN_WAX, SB_ICE) ||
                            SandboxPairIs(Material, Other, SB_MOLTEN_WAX, SB_SNOW)) {
                            if (Material == SB_MOLTEN_WAX) {
                              gSandboxCells[I] = SB_WAX;
                              gSandboxCells[J] = SB_WATER;
                            } else {
                              gSandboxCells[J] = SB_WAX;
                              gSandboxCells[I] = SB_WATER;
                            }
                            return;
                            }

                            /* Ice and snow quench molten glass and metals, making steam. */
                            if ((Material == SB_MOLTEN_GLASS &&
                              (Other == SB_ICE || Other == SB_SNOW)) ||
                              (Other == SB_MOLTEN_GLASS &&
                              (Material == SB_ICE || Material == SB_SNOW))) {
                              if (Material == SB_MOLTEN_GLASS) {
                                gSandboxCells[I] = SB_GLASS;
                                gSandboxCells[J] = SB_STEAM;
                              } else {
                                gSandboxCells[J] = SB_GLASS;
                                gSandboxCells[I] = SB_STEAM;
                              }
                              return;
                              }
                              if ((Material == SB_MOLTEN_IRON || Material == SB_MOLTEN_COPPER ||
                                Material == SB_MOLTEN_GOLD) &&
                                (Other == SB_ICE || Other == SB_SNOW)) {
                                UINT8 Solid = (Material == SB_MOLTEN_IRON) ? SB_IRON :
                                ((Material == SB_MOLTEN_COPPER) ? SB_COPPER : SB_GOLD);
                              gSandboxCells[I] = Solid;
                              gSandboxCells[J] = SB_STEAM;
                              return;
                                }
                                if ((Other == SB_MOLTEN_IRON || Other == SB_MOLTEN_COPPER ||
                                  Other == SB_MOLTEN_GOLD) &&
                                  (Material == SB_ICE || Material == SB_SNOW)) {
                                  UINT8 Solid = (Other == SB_MOLTEN_IRON) ? SB_IRON :
                                  ((Other == SB_MOLTEN_COPPER) ? SB_COPPER : SB_GOLD);
                                gSandboxCells[J] = Solid;
                                gSandboxCells[I] = SB_STEAM;
                                return;
                                  }

                                  /* Steam condenses on cool stone, glass, brick and ceramic surfaces. */
                                  if (Material == SB_STEAM &&
                                    (Other == SB_STONE || Other == SB_GLASS || Other == SB_WALL ||
                                    Other == SB_BRICK || Other == SB_CERAMIC)) {
                                    gSandboxCells[I] = SB_WATER;
                                  return;
                                    }
                                    if (Other == SB_STEAM &&
                                      (Material == SB_STONE || Material == SB_GLASS || Material == SB_WALL ||
                                      Material == SB_BRICK || Material == SB_CERAMIC)) {
                                      gSandboxCells[J] = SB_WATER;
                                    return;
                                      }

                                      /* Sponges soak up syrup; acid damages a sponge. */
                                      if (SandboxPairIs(Material, Other, SB_SPONGE, SB_SYRUP) ||
                                        SandboxPairIs(Material, Other, SB_WET_SPONGE, SB_SYRUP)) {
                                        if (Material == SB_SPONGE || Material == SB_WET_SPONGE) {
                                          gSandboxCells[I] = SB_SYRUP_SPONGE;
                                          gSandboxCells[J] = SB_EMPTY;
                                        } else {
                                          gSandboxCells[J] = SB_SYRUP_SPONGE;
                                          gSandboxCells[I] = SB_EMPTY;
                                        }
                                        return;
                                        }
                                        if (SandboxPairIs(Material, Other, SB_SPONGE, SB_ACID) ||
                                          SandboxPairIs(Material, Other, SB_WET_SPONGE, SB_ACID)) {
                                          if (Material == SB_SPONGE || Material == SB_WET_SPONGE) {
                                            gSandboxCells[I] = SB_DAMAGED_SPONGE;
                                            gSandboxCells[J] = SB_WATER;
                                          } else {
                                            gSandboxCells[J] = SB_DAMAGED_SPONGE;
                                            gSandboxCells[I] = SB_WATER;
                                          }
                                          return;
                                          }

                                          /* Some plastics are attacked by acid; the flakes are a game visual. */
                                          if (SandboxPairIs(Material, Other, SB_PLASTIC, SB_ACID)) {
                                            if (Material == SB_PLASTIC) {
                                              gSandboxCells[I] = SB_PLASTIC_FLAKES;
                                              gSandboxCells[J] = SB_WATER;
                                            } else {
                                              gSandboxCells[J] = SB_PLASTIC_FLAKES;
                                              gSandboxCells[I] = SB_WATER;
                                            }
                                            return;
                                          }

                                          /* Petroleum can swell some rubber materials. */
                                          if (SandboxPairIs(Material, Other, SB_RUBBER, SB_OIL)) {
                                            if (Material == SB_RUBBER) {
                                              gSandboxCells[I] = SB_SWOLLEN_RUBBER;
                                              gSandboxCells[J] = SB_EMPTY;
                                            } else {
                                              gSandboxCells[J] = SB_SWOLLEN_RUBBER;
                                              gSandboxCells[I] = SB_EMPTY;
                                            }
                                            return;
                                          }

                                          /* Hot carbon and steam produce carbon monoxide and hydrogen. */
                                          if (SandboxPairIs(Material, Other, SB_CARBON, SB_STEAM) &&
                                            (SandboxHasNeighbor(X, Y, SB_FIRE) ||
                                            SandboxHasNeighbor(NX, NY, SB_FIRE))) {
                                            if (Material == SB_CARBON) {
                                              gSandboxCells[I] = SB_CARBON_MONOXIDE;
                                              gSandboxCells[J] = SB_HYDROGEN;
                                            } else {
                                              gSandboxCells[J] = SB_CARBON_MONOXIDE;
                                              gSandboxCells[I] = SB_HYDROGEN;
                                            }
                                            return;
                                            }

                                            /* Heated copper oxidizes in nearby oxygen. */
                                            if (SandboxPairIs(Material, Other, SB_COPPER, SB_OXYGEN) &&
                                              (SandboxHasNeighbor(X, Y, SB_FIRE) ||
                                              SandboxHasNeighbor(NX, NY, SB_FIRE))) {
                                              if (Material == SB_COPPER) {
                                                gSandboxCells[I] = SB_COPPER_OXIDE;
                                                gSandboxCells[J] = SB_EMPTY;
                                              } else {
                                                gSandboxCells[J] = SB_COPPER_OXIDE;
                                                gSandboxCells[I] = SB_EMPTY;
                                              }
                                              return;
                                              }

                                              /* Carbon monoxide burns to carbon dioxide; sulfur dioxide dissolves in water. */
                                              if (SandboxPairIs(Material, Other, SB_CARBON_MONOXIDE, SB_OXYGEN) &&
                                                (SandboxHasNeighbor(X, Y, SB_FIRE) ||
                                                SandboxHasNeighbor(NX, NY, SB_FIRE))) {
                                                if (Material == SB_CARBON_MONOXIDE) {
                                                  gSandboxCells[I] = SB_CARBON_DIOXIDE;
                                                  gSandboxCells[J] = SB_EMPTY;
                                                } else {
                                                  gSandboxCells[J] = SB_CARBON_DIOXIDE;
                                                  gSandboxCells[I] = SB_EMPTY;
                                                }
                                                return;
                                                }
                                                if (SandboxPairIs(Material, Other, SB_SULFUR_DIOXIDE, SB_WATER)) {
                                                  if (Material == SB_SULFUR_DIOXIDE) {
                                                    gSandboxCells[I] = SB_ACID;
                                                    gSandboxCells[J] = SB_EMPTY;
                                                  } else {
                                                    gSandboxCells[J] = SB_ACID;
                                                    gSandboxCells[I] = SB_EMPTY;
                                                  }
                                                  return;
                                                }

                                                /* Heated iron sulfide oxidizes into rust and sulfur dioxide. */
                                                if (SandboxPairIs(Material, Other, SB_IRON_SULFIDE, SB_OXYGEN) &&
                                                  (SandboxHasNeighbor(X, Y, SB_FIRE) ||
                                                  SandboxHasNeighbor(NX, NY, SB_FIRE))) {
                                                  if (Material == SB_IRON_SULFIDE) {
                                                    gSandboxCells[I] = SB_RUST;
                                                    gSandboxCells[J] = SB_SULFUR_DIOXIDE;
                                                  } else {
                                                    gSandboxCells[J] = SB_RUST;
                                                    gSandboxCells[I] = SB_SULFUR_DIOXIDE;
                                                  }
                                                  return;
                                                  }

                                                  /* Burning plastic flakes and syrup-soaked sponge leave smoke. */
                                                  if (SandboxPairIs(Material, Other, SB_FIRE, SB_PLASTIC_FLAKES) ||
                                                    SandboxPairIs(Material, Other, SB_FIRE, SB_SYRUP_SPONGE) ||
                                                    SandboxPairIs(Material, Other, SB_FIRE, SB_SWOLLEN_RUBBER)) {
                                                    if (Material == SB_FIRE) gSandboxCells[J] = SB_SMOKE;
                                                    else gSandboxCells[I] = SB_SMOKE;
                                                    return;
                                                    }

                                                    /* Warm water dissolves caramel back into a syrup-like mixture. */
                                                    if (SandboxPairIs(Material, Other, SB_CARAMEL, SB_WATER)) {
                                                      if (Material == SB_CARAMEL) {
                                                        gSandboxCells[I] = SB_SYRUP;
                                                        gSandboxCells[J] = SB_EMPTY;
                                                      } else {
                                                        gSandboxCells[J] = SB_SYRUP;
                                                        gSandboxCells[I] = SB_EMPTY;
                                                      }
                                                      return;
                                                    }

                                                    /* ------------------------------------------------------------
                                                     * EXISTING REACTIONS CONTINUE BELOW.
                                                     * ------------------------------------------------------------ */

                                                    /* Paper becomes pulp in water; wood darkens and becomes wet. */
                                                    if (SandboxPairIs(Material, Other, SB_WATER, SB_PAPER)) {
                                                      if (Material == SB_PAPER) gSandboxCells[I] = SB_PULP;
                                                      else gSandboxCells[J] = SB_PULP;
                                                      if (Material == SB_WATER) gSandboxCells[I] = SB_EMPTY;
                                                      else gSandboxCells[J] = SB_EMPTY;
                                                      return;
                                                    }
                                                    if (SandboxPairIs(Material, Other, SB_WATER, SB_WOOD)) {
                                                      if (Material == SB_WOOD) gSandboxCells[I] = SB_WET_WOOD;
                                                      else gSandboxCells[J] = SB_WET_WOOD;
                                                      if (Material == SB_WATER) gSandboxCells[I] = SB_EMPTY;
                                                      else gSandboxCells[J] = SB_EMPTY;
                                                      return;
                                                    }
                                                    if (SandboxPairIs(Material, Other, SB_WATER, SB_ASH)) {
                                                      if (Material == SB_ASH) gSandboxCells[I] = SB_SLURRY;
                                                      else gSandboxCells[J] = SB_SLURRY;
                                                      if (Material == SB_WATER) gSandboxCells[I] = SB_EMPTY;
                                                      else gSandboxCells[J] = SB_EMPTY;
                                                      return;
                                                    }

                                                    /* Ice and snow melt in contact with liquid water. */
                                                    if (SandboxPairIs(Material, Other, SB_WATER, SB_ICE) ||
                                                      SandboxPairIs(Material, Other, SB_WATER, SB_SNOW)) {
                                                      gSandboxCells[I] = SB_WATER;
                                                    gSandboxCells[J] = SB_WATER;
                                                    return;
                                                      }

                                                      /* Salt helps melt ice/snow; the result is represented as brine. */
                                                      if (SandboxPairIs(Material, Other, SB_SALT, SB_ICE) ||
                                                        SandboxPairIs(Material, Other, SB_SALT, SB_SNOW)) {
                                                        if (Material == SB_SALT) {
                                                          gSandboxCells[I] = SB_EMPTY;
                                                          gSandboxCells[J] = SB_BRINE;
                                                        } else {
                                                          gSandboxCells[J] = SB_EMPTY;
                                                          gSandboxCells[I] = SB_BRINE;
                                                        }
                                                        return;
                                                        }

                                                        /* Steam condenses on ice or snow. */
                                                        if (SandboxPairIs(Material, Other, SB_STEAM, SB_ICE) ||
                                                          SandboxPairIs(Material, Other, SB_STEAM, SB_SNOW)) {
                                                          if (Material == SB_STEAM) {
                                                            gSandboxCells[I] = SB_EMPTY;
                                                            gSandboxCells[J] = SB_WATER;
                                                          } else {
                                                            gSandboxCells[J] = SB_EMPTY;
                                                            gSandboxCells[I] = SB_WATER;
                                                          }
                                                          return;
                                                          }

                                                          /* Carbon dioxide in water makes visible bubbles (fizzy water). */
                                                          if (SandboxPairIs(Material, Other, SB_WATER, SB_CARBON_DIOXIDE)) {
                                                            if (Material == SB_CARBON_DIOXIDE) gSandboxCells[I] = SB_BUBBLES;
                                                            else gSandboxCells[J] = SB_BUBBLES;
                                                            return;
                                                          }

                                                          /* Water dissolves baking soda and mixes with alcohol or vinegar. */
                                                          if (SandboxPairIs(Material, Other, SB_WATER, SB_BAKING_SODA)) {
                                                            if (Material == SB_BAKING_SODA) gSandboxCells[I] = SB_SODA_SOLUTION;
                                                            else gSandboxCells[J] = SB_SODA_SOLUTION;
                                                            if (Material == SB_WATER) gSandboxCells[I] = SB_EMPTY;
                                                            else gSandboxCells[J] = SB_EMPTY;
                                                            return;
                                                          }
                                                          if (SandboxPairIs(Material, Other, SB_WATER, SB_ALCOHOL)) {
                                                            if (Material == SB_ALCOHOL) gSandboxCells[I] = SB_DILUTED_ALCOHOL;
                                                            else gSandboxCells[J] = SB_DILUTED_ALCOHOL;
                                                            if (Material == SB_WATER) gSandboxCells[I] = SB_EMPTY;
                                                            else gSandboxCells[J] = SB_EMPTY;
                                                            return;
                                                          }
                                                          if (SandboxPairIs(Material, Other, SB_WATER, SB_VINEGAR)) {
                                                            if (Material == SB_VINEGAR) gSandboxCells[I] = SB_DILUTED_VINEGAR;
                                                            else gSandboxCells[J] = SB_DILUTED_VINEGAR;
                                                            if (Material == SB_WATER) gSandboxCells[I] = SB_EMPTY;
                                                            else gSandboxCells[J] = SB_EMPTY;
                                                            return;
                                                          }

                                                          /* Sponges can soak up oil as well as water. */
                                                          if (SandboxPairIs(Material, Other, SB_SPONGE, SB_OIL) ||
                                                            SandboxPairIs(Material, Other, SB_WET_SPONGE, SB_OIL)) {
                                                            if (Material == SB_OIL) gSandboxCells[J] = SB_OIL_SPONGE;
                                                            else gSandboxCells[I] = SB_OIL_SPONGE;
                                                            if (Material == SB_OIL) gSandboxCells[I] = SB_EMPTY;
                                                            else gSandboxCells[J] = SB_EMPTY;
                                                            return;
                                                            }

                                                            /* Seeds can sprout in clay, damp sponge, or ash-rich soil. */
                                                            if ((SandboxPairIs(Material, Other, SB_SEED, SB_CLAY) ||
                                                              SandboxPairIs(Material, Other, SB_SEED, SB_WET_SPONGE) ||
                                                              SandboxPairIs(Material, Other, SB_SEED, SB_ASH)) &&
                                                              (SandboxRandom() & 7U) == 0) {
                                                              if (Material == SB_SEED) gSandboxCells[I] = SB_PLANT;
                                                              else gSandboxCells[J] = SB_PLANT;
                                                              return;
                                                              }

                                                              /* Plant life uses nearby CO2 and releases oxygen (game-time photosynthesis). */
                                                              if (SandboxPairIs(Material, Other, SB_PLANT, SB_CARBON_DIOXIDE) &&
                                                                gSandboxTick % 45U == 0) {
                                                                if (Material == SB_CARBON_DIOXIDE) gSandboxCells[I] = SB_OXYGEN;
                                                                else gSandboxCells[J] = SB_OXYGEN;
                                                                return;
                                                                }

                                                                /* Fire can bake clay, dry fog, and transform paper-like materials. */
                                                                if (SandboxPairIs(Material, Other, SB_FIRE, SB_CLAY)) {
                                                                  if (Material == SB_CLAY) gSandboxCells[I] = SB_CERAMIC;
                                                                  else gSandboxCells[J] = SB_CERAMIC;
                                                                  return;
                                                                }
                                                                if (SandboxPairIs(Material, Other, SB_FIRE, SB_PAPER)) {
                                                                  if (Material == SB_PAPER) gSandboxCells[I] = SB_ASH;
                                                                  else gSandboxCells[J] = SB_ASH;
                                                                  return;
                                                                }
                                                                if (SandboxPairIs(Material, Other, SB_FIRE, SB_PULP) ||
                                                                  SandboxPairIs(Material, Other, SB_FIRE, SB_CONFETTI)) {
                                                                  if (Material == SB_FIRE) gSandboxCells[J] = SB_ASH;
                                                                  else gSandboxCells[I] = SB_ASH;
                                                                  return;
                                                                  }
                                                                  if (SandboxPairIs(Material, Other, SB_FIRE, SB_WET_WOOD)) {
                                                                    if (Material == SB_FIRE) {
                                                                      gSandboxCells[I] = SB_STEAM;
                                                                      gSandboxCells[J] = SB_SMOKE;
                                                                    } else {
                                                                      gSandboxCells[J] = SB_STEAM;
                                                                      gSandboxCells[I] = SB_SMOKE;
                                                                    }
                                                                    return;
                                                                  }
                                                                  if (SandboxPairIs(Material, Other, SB_FIRE, SB_FOG)) {
                                                                    if (Material == SB_FIRE) gSandboxCells[J] = SB_STEAM;
                                                                    else gSandboxCells[I] = SB_STEAM;
                                                                    return;
                                                                  }
                                                                  if (SandboxPairIs(Material, Other, SB_FIRE, SB_SAND) &&
                                                                    (SandboxRandom() & 31U) == 0) {
                                                                    if (Material == SB_SAND) gSandboxCells[I] = SB_GLASS;
                                                                    else gSandboxCells[J] = SB_GLASS;
                                                                    return;
                                                                    }
                                                                    if (SandboxPairIs(Material, Other, SB_FIRE, SB_LIMESTONE) &&
                                                                      (SandboxRandom() & 31U) == 0) {
                                                                      if (Material == SB_LIMESTONE) {
                                                                        gSandboxCells[I] = SB_QUICKLIME;
                                                                        gSandboxCells[J] = SB_CARBON_DIOXIDE;
                                                                      } else {
                                                                        gSandboxCells[J] = SB_QUICKLIME;
                                                                        gSandboxCells[I] = SB_CARBON_DIOXIDE;
                                                                      }
                                                                      return;
                                                                      }
                                                                      if (SandboxPairIs(Material, Other, SB_FIRE, SB_BAKING_SODA) &&
                                                                        (SandboxRandom() & 15U) == 0) {
                                                                        if (Material == SB_BAKING_SODA) {
                                                                          gSandboxCells[I] = SB_ASH;
                                                                          gSandboxCells[J] = SB_CARBON_DIOXIDE;
                                                                        } else {
                                                                          gSandboxCells[J] = SB_ASH;
                                                                          gSandboxCells[I] = SB_CARBON_DIOXIDE;
                                                                        }
                                                                        return;
                                                                        }

                                                                        /* Heated mud hardens into brick; quicklime with water hardens to stone. */
                                                                        if (SandboxPairIs(Material, Other, SB_FIRE, SB_MUD) &&
                                                                          (SandboxRandom() & 15U) == 0) {
                                                                          if (Material == SB_MUD) gSandboxCells[I] = SB_BRICK;
                                                                          else gSandboxCells[J] = SB_BRICK;
                                                                          return;
                                                                          }
                                                                          if (SandboxPairIs(Material, Other, SB_QUICKLIME, SB_WATER)) {
                                                                            if (Material == SB_QUICKLIME) gSandboxCells[I] = SB_STONE;
                                                                            else gSandboxCells[J] = SB_STONE;
                                                                            if (Material == SB_WATER) gSandboxCells[I] = SB_EMPTY;
                                                                            else gSandboxCells[J] = SB_EMPTY;
                                                                            return;
                                                                          }

                                                                          /* Lava chars organics, softens glass, and melts metals in this visual model. */
                                                                          if (SandboxPairIs(Material, Other, SB_LAVA, SB_WOOD)) {
                                                                            if (Material == SB_WOOD) gSandboxCells[I] = SB_CARBON;
                                                                            else gSandboxCells[J] = SB_CARBON;
                                                                            return;
                                                                          }
                                                                          if (SandboxPairIs(Material, Other, SB_LAVA, SB_PLANT) ||
                                                                            SandboxPairIs(Material, Other, SB_LAVA, SB_PAPER)) {
                                                                            if (Material == SB_LAVA) gSandboxCells[J] = SB_ASH;
                                                                            else gSandboxCells[I] = SB_ASH;
                                                                            return;
                                                                            }
                                                                            if (SandboxPairIs(Material, Other, SB_LAVA, SB_PLASTIC) ||
                                                                              SandboxPairIs(Material, Other, SB_LAVA, SB_RUBBER)) {
                                                                              if (Material == SB_LAVA) gSandboxCells[J] = SB_SMOKE;
                                                                              else gSandboxCells[I] = SB_SMOKE;
                                                                              return;
                                                                              }
                                                                              if (SandboxPairIs(Material, Other, SB_LAVA, SB_BRICK)) {
                                                                                if (Material == SB_LAVA) gSandboxCells[J] = SB_CERAMIC;
                                                                                else gSandboxCells[I] = SB_CERAMIC;
                                                                                return;
                                                                              }
                                                                              if (SandboxPairIs(Material, Other, SB_LAVA, SB_GLASS)) {
                                                                                if (Material == SB_LAVA) gSandboxCells[J] = SB_MOLTEN_GLASS;
                                                                                else gSandboxCells[I] = SB_MOLTEN_GLASS;
                                                                                return;
                                                                              }
                                                                              if (SandboxPairIs(Material, Other, SB_LAVA, SB_IRON)) {
                                                                                if (Material == SB_LAVA) gSandboxCells[J] = SB_MOLTEN_IRON;
                                                                                else gSandboxCells[I] = SB_MOLTEN_IRON;
                                                                                return;
                                                                              }
                                                                              if (SandboxPairIs(Material, Other, SB_LAVA, SB_COPPER)) {
                                                                                if (Material == SB_LAVA) gSandboxCells[J] = SB_MOLTEN_COPPER;
                                                                                else gSandboxCells[I] = SB_MOLTEN_COPPER;
                                                                                return;
                                                                              }
                                                                              if (SandboxPairIs(Material, Other, SB_LAVA, SB_GOLD)) {
                                                                                if (Material == SB_LAVA) gSandboxCells[J] = SB_MOLTEN_GOLD;
                                                                                else gSandboxCells[I] = SB_MOLTEN_GOLD;
                                                                                return;
                                                                              }

                                                                              /* Cooling turns molten materials back into their solid forms. */
                                                                              if (SandboxPairIs(Material, Other, SB_MOLTEN_GLASS, SB_WATER)) {
                                                                                if (Material == SB_MOLTEN_GLASS) gSandboxCells[I] = SB_GLASS;
                                                                                else gSandboxCells[J] = SB_GLASS;
                                                                                if (Material == SB_WATER) gSandboxCells[I] = SB_STEAM;
                                                                                else gSandboxCells[J] = SB_STEAM;
                                                                                return;
                                                                              }
                                                                              if (SandboxPairIs(Material, Other, SB_MOLTEN_IRON, SB_WATER) ||
                                                                                SandboxPairIs(Material, Other, SB_MOLTEN_COPPER, SB_WATER) ||
                                                                                SandboxPairIs(Material, Other, SB_MOLTEN_GOLD, SB_WATER)) {
                                                                                UINT8 Solid = (Material == SB_MOLTEN_IRON || Other == SB_MOLTEN_IRON)
                                                                                ? SB_IRON : ((Material == SB_MOLTEN_COPPER || Other == SB_MOLTEN_COPPER)
                                                                                ? SB_COPPER : SB_GOLD);
                                                                              if (Material == SB_WATER) {
                                                                                gSandboxCells[I] = SB_STEAM;
                                                                                gSandboxCells[J] = Solid;
                                                                              } else {
                                                                                gSandboxCells[J] = SB_STEAM;
                                                                                gSandboxCells[I] = Solid;
                                                                              }
                                                                              return;
                                                                                }

                                                                                /* More slow, everyday changes. */
                                                                                if (SandboxPairIs(Material, Other, SB_SAND, SB_OIL) &&
                                                                                  (SandboxRandom() & 63U) == 0) {
                                                                                  if (Material == SB_SAND) gSandboxCells[I] = SB_ASPHALT;
                                                                                  else gSandboxCells[J] = SB_ASPHALT;
                                                                                  return;
                                                                                  }

                                                                                  /* ------------------------------------------------------------
                                                                                   * INTENTIONALLY SILLY SANDBOX-ONLY COMBINATIONS
                                                                                   * ------------------------------------------------------------ */
                                                                                  if (SandboxPairIs(Material, Other, SB_GOLD, SB_PLANT) &&
                                                                                    (SandboxRandom() & 63U) == 0) {
                                                                                    if (Material == SB_GOLD) gSandboxCells[I] = SB_GLITTER;
                                                                                    else gSandboxCells[J] = SB_GLITTER;
                                                                                    return;
                                                                                    }
                                                                                    if (SandboxPairIs(Material, Other, SB_HELIUM, SB_WATER) &&
                                                                                      (SandboxRandom() & 7U) == 0) {
                                                                                      if (Material == SB_HELIUM) gSandboxCells[I] = SB_BUBBLES;
                                                                                      else gSandboxCells[J] = SB_BUBBLES;
                                                                                      return;
                                                                                      }
                                                                                      if (SandboxPairIs(Material, Other, SB_PAPER, SB_SNOW) &&
                                                                                        (SandboxRandom() & 31U) == 0) {
                                                                                        if (Material == SB_PAPER) gSandboxCells[I] = SB_CONFETTI;
                                                                                        else gSandboxCells[J] = SB_CONFETTI;
                                                                                        return;
                                                                                        }
                                                                                        if (SandboxPairIs(Material, Other, SB_HELIUM, SB_SPONGE) &&
                                                                                          (SandboxRandom() & 31U) == 0) {
                                                                                          if (Material == SB_HELIUM) gSandboxCells[I] = SB_FOAM;
                                                                                          else gSandboxCells[J] = SB_FOAM;
                                                                                          return;
                                                                                          }
                                                                                          if (SandboxPairIs(Material, Other, SB_GLASS, SB_GLITTER) &&
                                                                                            (SandboxRandom() & 31U) == 0) {
                                                                                            if (Material == SB_GLASS) gSandboxCells[J] = SB_EMPTY;
                                                                                            else gSandboxCells[I] = SB_EMPTY;
                                                                                            return;
                                                                                            }
                                                                                            if (SandboxPairIs(Material, Other, SB_DILUTED_VINEGAR, SB_BAKING_SODA) ||
                                                                                              SandboxPairIs(Material, Other, SB_DILUTED_VINEGAR, SB_SODA_SOLUTION) ||
                                                                                              SandboxPairIs(Material, Other, SB_ACID, SB_SODA_SOLUTION)) {
                                                                                              gSandboxCells[I] = SB_WATER;
                                                                                            gSandboxCells[J] = SB_CARBON_DIOXIDE;
                                                                                          return;
                                                                                              }
                                                                                              if (SandboxPairIs(Material, Other, SB_DILUTED_VINEGAR, SB_LIMESTONE)) {
                                                                                                gSandboxCells[I] = SB_WATER;
                                                                                                gSandboxCells[J] = SB_CARBON_DIOXIDE;
                                                                                                return;
                                                                                              }
                                                                                              if (SandboxPairIs(Material, Other, SB_WATER, SB_CONFETTI)) {
                                                                                                if (Material == SB_CONFETTI) gSandboxCells[I] = SB_PULP;
                                                                                                else gSandboxCells[J] = SB_PULP;
                                                                                                if (Material == SB_WATER) gSandboxCells[I] = SB_EMPTY;
                                                                                                else gSandboxCells[J] = SB_EMPTY;
                                                                                                return;
                                                                                              }
                                                                                              if (SandboxPairIs(Material, Other, SB_FIRE, SB_OIL_SPONGE)) {
                                                                                                if (Material == SB_FIRE) gSandboxCells[J] = SB_SMOKE;
                                                                                                else gSandboxCells[I] = SB_SMOKE;
                                                                                                return;
                                                                                              }
                                                                                              if (SandboxPairIs(Material, Other, SB_FIRE, SB_FOAM)) {
                                                                                                if (Material == SB_FIRE) gSandboxCells[J] = SB_STEAM;
                                                                                                else gSandboxCells[I] = SB_STEAM;
                                                                                                return;
                                                                                              }
                                                                                              if (SandboxPairIs(Material, Other, SB_FIRE, SB_BUBBLES)) {
                                                                                                if (Material == SB_FIRE) gSandboxCells[J] = SB_STEAM;
                                                                                                else gSandboxCells[I] = SB_STEAM;
                                                                                                return;
                                                                                              }
                                                                                              if (SandboxPairIs(Material, Other, SB_FIRE, SB_ASPHALT)) {
                                                                                                if (Material == SB_FIRE) gSandboxCells[J] = SB_SMOKE;
                                                                                                else gSandboxCells[I] = SB_SMOKE;
                                                                                                return;
                                                                                              }

                                                                                              /* Two deliberately ridiculous easter-egg reactions. */
                                                                                              if (SandboxPairIs(Material, Other, SB_GOLD, SB_SNOW) &&
                                                                                                (SandboxRandom() & 31U) == 0) {
                                                                                                if (Material == SB_GOLD) gSandboxCells[I] = SB_GLITTER;
                                                                                                else gSandboxCells[J] = SB_GLITTER;
                                                                                                return;
                                                                                                }
                                                                                                if (SandboxPairIs(Material, Other, SB_HELIUM, SB_SAND) &&
                                                                                                  (SandboxRandom() & 31U) == 0) {
                                                                                                  if (Material == SB_HELIUM) gSandboxCells[I] = SB_CONFETTI;
                                                                                                  else gSandboxCells[J] = SB_CONFETTI;
                                                                                                  return;
                                                                                                  }

                                                                                                  /* Vinegar and baking soda produce carbon dioxide and water. */
                                                                                                  if ((Material == SB_VINEGAR && Other == SB_BAKING_SODA) ||
                                                                                                    (Material == SB_BAKING_SODA && Other == SB_VINEGAR) ||
                                                                                                    (Material == SB_ACID && Other == SB_BAKING_SODA) ||
                                                                                                    (Material == SB_BAKING_SODA && Other == SB_ACID)) {
                                                                                                    gSandboxCells[I] = SB_WATER;
                                                                                                  gSandboxCells[J] = SB_CARBON_DIOXIDE;
                                                                                                  return;
                                                                                                    }

                                                                                                    /* Salt and sugar dissolve into water; brine and syrup are reaction products. */
                                                                                                    if ((Material == SB_WATER && Other == SB_SALT) ||
                                                                                                      (Material == SB_SALT && Other == SB_WATER)) {
                                                                                                      if ((SandboxRandom() & 3U) == 0) {
                                                                                                        if (Material == SB_WATER) gSandboxCells[I] = SB_BRINE;
                                                                                                        else gSandboxCells[J] = SB_BRINE;
                                                                                                        if (Material == SB_WATER) gSandboxCells[J] = SB_EMPTY;
                                                                                                        else gSandboxCells[I] = SB_EMPTY;
                                                                                                      }
                                                                                                      return;
                                                                                                      }
                                                                                                      if ((Material == SB_WATER && Other == SB_SUGAR) ||
                                                                                                        (Material == SB_SUGAR && Other == SB_WATER)) {
                                                                                                        if ((SandboxRandom() & 3U) == 0) {
                                                                                                          if (Material == SB_WATER) gSandboxCells[I] = SB_SYRUP;
                                                                                                          else gSandboxCells[J] = SB_SYRUP;
                                                                                                          if (Material == SB_WATER) gSandboxCells[J] = SB_EMPTY;
                                                                                                          else gSandboxCells[I] = SB_EMPTY;
                                                                                                        }
                                                                                                        return;
                                                                                                        }

                                                                                                        /* Water plus loose earth/clay makes mud. */
                                                                                                        if ((Material == SB_SAND || Material == SB_CLAY) && Other == SB_WATER) {
                                                                                                          if ((SandboxRandom() & 7U) == 0) gSandboxCells[I] = SB_MUD;
                                                                                                          return;
                                                                                                        }
                                                                                                        if ((Material == SB_WATER) &&
                                                                                                          (Other == SB_SAND || Other == SB_CLAY)) {
                                                                                                          if ((SandboxRandom() & 7U) == 0) gSandboxCells[J] = SB_MUD;
                                                                                                          return;
                                                                                                          }

                                                                                                          /* Seeds sprout in contact with water or damp soil. */
                                                                                                          if (Material == SB_SEED &&
                                                                                                            (Other == SB_WATER || Other == SB_MUD)) {
                                                                                                            if ((SandboxRandom() & 15U) == 0) gSandboxCells[I] = SB_PLANT;
                                                                                                            return;
                                                                                                            }
                                                                                                            if (Other == SB_SEED &&
                                                                                                              (Material == SB_WATER || Material == SB_MUD)) {
                                                                                                              if ((SandboxRandom() & 15U) == 0) gSandboxCells[J] = SB_PLANT;
                                                                                                              return;
                                                                                                              }

                                                                                                              /* A sponge absorbs adjacent water and becomes visibly wet. */
                                                                                                              if ((Material == SB_SPONGE && Other == SB_WATER) ||
                                                                                                                (Material == SB_WATER && Other == SB_SPONGE)) {
                                                                                                                if (Material == SB_SPONGE) gSandboxCells[I] = SB_WET_SPONGE;
                                                                                                                else gSandboxCells[J] = SB_WET_SPONGE;
                                                                                                                if (Material == SB_WATER) gSandboxCells[I] = SB_EMPTY;
                                                                                                                else gSandboxCells[J] = SB_EMPTY;
                                                                                                                return;
                                                                                                                }

                                                                                                                /* Lava melts water/ice and can turn sand into glass. */
                                                                                                                if ((Material == SB_LAVA && Other == SB_WATER) ||
                                                                                                                  (Material == SB_WATER && Other == SB_LAVA)) {
                                                                                                                  if (Material == SB_LAVA) {
                                                                                                                    gSandboxCells[I] = SB_STONE;
                                                                                                                    gSandboxCells[J] = SB_STEAM;
                                                                                                                  } else {
                                                                                                                    gSandboxCells[J] = SB_STONE;
                                                                                                                    gSandboxCells[I] = SB_STEAM;
                                                                                                                  }
                                                                                                                  return;
                                                                                                                  }
                                                                                                                  if ((Material == SB_LAVA && Other == SB_ICE) ||
                                                                                                                    (Material == SB_ICE && Other == SB_LAVA) ||
                                                                                                                    (Material == SB_FIRE && (Other == SB_ICE || Other == SB_SNOW)) ||
                                                                                                                    ((Material == SB_ICE || Material == SB_SNOW) && Other == SB_FIRE)) {
                                                                                                                    if (Material == SB_LAVA || Material == SB_FIRE) {
                                                                                                                      gSandboxCells[J] = SB_WATER;
                                                                                                                    } else {
                                                                                                                      gSandboxCells[I] = SB_WATER;
                                                                                                                    }
                                                                                                                    return;
                                                                                                                    }
                                                                                                                    if ((Material == SB_LAVA && Other == SB_SAND) ||
                                                                                                                      (Material == SB_SAND && Other == SB_LAVA)) {
                                                                                                                      if (Material == SB_LAVA) gSandboxCells[J] = SB_GLASS;
                                                                                                                      else gSandboxCells[I] = SB_GLASS;
                                                                                                                      return;
                                                                                                                      }
                                                                                                                      if ((Material == SB_LAVA && Other == SB_CLAY) ||
                                                                                                                        (Material == SB_CLAY && Other == SB_LAVA)) {
                                                                                                                        if (Material == SB_LAVA) gSandboxCells[J] = SB_CERAMIC;
                                                                                                                        else gSandboxCells[I] = SB_CERAMIC;
                                                                                                                        return;
                                                                                                                        }

                                                                                                                        /* Flames are extinguished by water or carbon dioxide. */
                                                                                                                        if ((Material == SB_FIRE && Other == SB_WATER) ||
                                                                                                                          (Material == SB_WATER && Other == SB_FIRE)) {
                                                                                                                          if (Material == SB_FIRE) gSandboxCells[I] = SB_SMOKE;
                                                                                                                          else gSandboxCells[J] = SB_SMOKE;
                                                                                                                          if (Material == SB_FIRE) gSandboxCells[J] = SB_STEAM;
                                                                                                                          else gSandboxCells[I] = SB_STEAM;
                                                                                                                          return;
                                                                                                                          }
                                                                                                                          if ((Material == SB_FIRE && Other == SB_CARBON_DIOXIDE) ||
                                                                                                                            (Material == SB_CARBON_DIOXIDE && Other == SB_FIRE)) {
                                                                                                                            if (Material == SB_FIRE) gSandboxCells[I] = SB_SMOKE;
                                                                                                                            else gSandboxCells[J] = SB_SMOKE;
                                                                                                                            if (Material == SB_FIRE) gSandboxCells[J] = SB_EMPTY;
                                                                                                                            else gSandboxCells[I] = SB_EMPTY;
                                                                                                                            return;
                                                                                                                            }

                                                                                                                            /* Oxygen supports combustion; fuel catches and leaves smoke/ash. */
                                                                                                                            if ((Material == SB_FIRE && Other == SB_OXYGEN) ||
                                                                                                                              (Material == SB_OXYGEN && Other == SB_FIRE)) {
                                                                                                                              if ((SandboxRandom() & 3U) == 0) {
                                                                                                                                if (Material == SB_FIRE) gSandboxCells[J] = SB_EMPTY;
                                                                                                                                else gSandboxCells[I] = SB_EMPTY;
                                                                                                                              }
                                                                                                                              return;
                                                                                                                              }
                                                                                                                              if (Material == SB_FIRE && SandboxIsFuel(Other)) {
                                                                                                                                if ((SandboxRandom() & 3U) == 0) {
                                                                                                                                  if (Other == SB_PAPER || Other == SB_RUBBER || Other == SB_PLASTIC ||
                                                                                                                                    Other == SB_PLANT || Other == SB_SULFUR)
                                                                                                                                    gSandboxCells[J] = SB_SMOKE;
                                                                                                                                  else if (Other == SB_WAX)
                                                                                                                                    gSandboxCells[J] = SB_OIL;
                                                                                                                                  else if (Other == SB_SUGAR)
                                                                                                                                    gSandboxCells[J] = SB_CARBON;
                                                                                                                                  else
                                                                                                                                    gSandboxCells[J] = SB_FIRE;
                                                                                                                                }
                                                                                                                                return;
                                                                                                                              }
                                                                                                                              if (Other == SB_FIRE && SandboxIsFuel(Material)) {
                                                                                                                                if ((SandboxRandom() & 3U) == 0) {
                                                                                                                                  if (Material == SB_PAPER || Material == SB_RUBBER ||
                                                                                                                                    Material == SB_PLASTIC || Material == SB_PLANT ||
                                                                                                                                    Material == SB_SULFUR)
                                                                                                                                    gSandboxCells[I] = SB_SMOKE;
                                                                                                                                  else if (Material == SB_WAX)
                                                                                                                                    gSandboxCells[I] = SB_OIL;
                                                                                                                                  else if (Material == SB_SUGAR)
                                                                                                                                    gSandboxCells[I] = SB_CARBON;
                                                                                                                                  else
                                                                                                                                    gSandboxCells[I] = SB_FIRE;
                                                                                                                                }
                                                                                                                                return;
                                                                                                                              }

                                                                                                                              /* Hydrogen and oxygen combine into water; carbon oxidizes into CO2. */
                                                                                                                              if (((Material == SB_HYDROGEN && Other == SB_OXYGEN) ||
                                                                                                                                (Material == SB_OXYGEN && Other == SB_HYDROGEN)) &&
                                                                                                                                (SandboxHasNeighbor(X, Y, SB_FIRE) ||
                                                                                                                                SandboxHasNeighbor(NX, NY, SB_FIRE))) {
                                                                                                                                gSandboxCells[I] = SB_WATER;
                                                                                                                              gSandboxCells[J] = SB_EMPTY;
                                                                                                                              return;
                                                                                                                                }
                                                                                                                                if (((Material == SB_CARBON && Other == SB_OXYGEN) ||
                                                                                                                                  (Material == SB_OXYGEN && Other == SB_CARBON)) &&
                                                                                                                                  (SandboxHasNeighbor(X, Y, SB_FIRE) ||
                                                                                                                                  SandboxHasNeighbor(NX, NY, SB_FIRE))) {
                                                                                                                                  if ((SandboxRandom() & 7U) == 0) {
                                                                                                                                    if (Material == SB_CARBON) gSandboxCells[I] = SB_CARBON_DIOXIDE;
                                                                                                                                    else gSandboxCells[J] = SB_CARBON_DIOXIDE;
                                                                                                                                    if (Material == SB_CARBON) gSandboxCells[J] = SB_EMPTY;
                                                                                                                                    else gSandboxCells[I] = SB_EMPTY;
                                                                                                                                  }
                                                                                                                                  return;
                                                                                                                                  }

                                                                                                                                  /* Acids react with limestone and iron, forming gas in this simplified model. */
                                                                                                                                  if ((Material == SB_ACID || Material == SB_VINEGAR) &&
                                                                                                                                    Other == SB_LIMESTONE) {
                                                                                                                                    gSandboxCells[I] = SB_WATER;
                                                                                                                                  gSandboxCells[J] = SB_CARBON_DIOXIDE;
                                                                                                                                  return;
                                                                                                                                    }
                                                                                                                                    if (Material == SB_LIMESTONE &&
                                                                                                                                      (Other == SB_ACID || Other == SB_VINEGAR)) {
                                                                                                                                      gSandboxCells[I] = SB_CARBON_DIOXIDE;
                                                                                                                                    gSandboxCells[J] = SB_WATER;
                                                                                                                                    return;
                                                                                                                                      }
                                                                                                                                      if (Material == SB_ACID && Other == SB_IRON) {
                                                                                                                                        gSandboxCells[I] = SB_WATER;
                                                                                                                                        gSandboxCells[J] = SB_HYDROGEN;
                                                                                                                                        return;
                                                                                                                                      }
                                                                                                                                      if (Material == SB_IRON && Other == SB_ACID) {
                                                                                                                                        gSandboxCells[I] = SB_HYDROGEN;
                                                                                                                                        gSandboxCells[J] = SB_WATER;
                                                                                                                                        return;
                                                                                                                                      }

                                                                                                                                      /* Wet iron slowly rusts; damp copper develops a green patina. */
                                                                                                                                      if (Material == SB_IRON && gSandboxTick % 90U == 0 &&
                                                                                                                                        SandboxHasNeighbor(X, Y, SB_WATER) &&
                                                                                                                                        SandboxHasNeighbor(X, Y, SB_OXYGEN)) {
                                                                                                                                        gSandboxCells[I] = SB_RUST;
                                                                                                                                      return;
                                                                                                                                        }
                                                                                                                                        if (Material == SB_COPPER && gSandboxTick % 120U == 0 &&
                                                                                                                                          SandboxHasNeighbor(X, Y, SB_WATER) &&
                                                                                                                                          SandboxHasNeighbor(X, Y, SB_OXYGEN)) {
                                                                                                                                          gSandboxCells[I] = SB_PATINA;
                                                                                                                                        return;
                                                                                                                                          }

                                                                                                                                          /* Fog condenses on a cold surface; wet sponge dries near fire. */
                                                                                                                                          if (Material == SB_FOG && Other == SB_ICE) {
                                                                                                                                            gSandboxCells[I] = SB_WATER;
                                                                                                                                            return;
                                                                                                                                          }
                                                                                                                                          if (Material == SB_WET_SPONGE && Other == SB_FIRE) {
                                                                                                                                            gSandboxCells[I] = SB_SPONGE;
                                                                                                                                            gSandboxCells[J] = SB_SMOKE;
                                                                                                                                            return;
                                                                                                                                          }
                }
              }

              STATIC BOOLEAN SandboxMove(
                INT32 X, INT32 Y,
                INT32 NX, INT32 NY,
                BOOLEAN SandCanDisplaceWater
              ) {
                if (NX < 0 || NX >= SANDBOX_GRID_W ||
                  NY < 0 || NY >= SANDBOX_GRID_H)
                  return FALSE;

                UINTN From = (UINTN)Y * SANDBOX_GRID_W + X;
                UINTN To = (UINTN)NY * SANDBOX_GRID_W + NX;
                UINT8 Material = gSandboxCells[From];
                UINT8 Destination = gSandboxCells[To];

                if (Destination == SB_EMPTY) {
                  gSandboxCells[To] = Material;
                  gSandboxCells[From] = SB_EMPTY;
                  gSandboxTemperature[To] = gSandboxTemperature[From];
                  gSandboxTemperature[From] = SANDBOX_AMBIENT_TEMP;
                  return TRUE;
                }

                if ((Material == SB_SAND || Material == SB_MUD) &&
                  Destination == SB_WATER &&
                  SandCanDisplaceWater) {
                  gSandboxCells[To] = Material;
                gSandboxCells[From] = SB_WATER;
                {
                  INT16 T = gSandboxTemperature[To];
                  gSandboxTemperature[To] = gSandboxTemperature[From];
                  gSandboxTemperature[From] = T;
                }
                return TRUE;
                  }

                  /* Water flowing into oil pushes oil upward. */
                  if (Material == SB_WATER && Destination == SB_OIL) {
                    gSandboxCells[To] = SB_WATER;
                    gSandboxCells[From] = SB_OIL;
                    {
                      INT16 T = gSandboxTemperature[To];
                      gSandboxTemperature[To] = gSandboxTemperature[From];
                      gSandboxTemperature[From] = T;
                    }
                    return TRUE;
                  }

                  return FALSE;
              }

              STATIC VOID SandboxUpdateThermal(VOID) {
                SandboxEnsureThermal();

                /* Heater, cooler, fire and lava are persistent temperature sources. */
                for (UINTN I = 0; I < SANDBOX_GRID_W * SANDBOX_GRID_H; I++) {
                  UINT8 Material = gSandboxCells[I];
                  INT16 Source = SandboxSourceTemperature(Material);
                  if (Material == SB_COOLER)
                    gSandboxTemperature[I] = Source;
                  else if (Source > SANDBOX_AMBIENT_TEMP &&
                    gSandboxTemperature[I] < Source)
                    gSandboxTemperature[I] = Source;
                }

                /*
                 * Heat flows from warmer cells to cooler neighbors. The simultaneous
                 * next-buffer update avoids scan-direction bias and keeps the model stable.
                 */
                for (INT32 Y = 0; Y < SANDBOX_GRID_H; Y++) {
                  for (INT32 X = 0; X < SANDBOX_GRID_W; X++) {
                    UINTN I = (UINTN)Y * SANDBOX_GRID_W + X;
                    INT32 Current = gSandboxTemperature[I];
                    INT32 Transfer = 0;

                    for (INT32 D = 0; D < 4; D++) {
                      INT32 NX = X;
                      INT32 NY = Y;
                      if (D == 0) NX--;
                      else if (D == 1) NX++;
                      else if (D == 2) NY--;
                      else NY++;

                      if (NX < 0 || NX >= SANDBOX_GRID_W ||
                        NY < 0 || NY >= SANDBOX_GRID_H)
                        continue;

                      UINTN J = (UINTN)NY * SANDBOX_GRID_W + NX;
                      INT32 Difference = (INT32)gSandboxTemperature[J] - Current;
                      UINT8 MaterialA = gSandboxCells[I];
                      UINT8 MaterialB = gSandboxCells[J];
                      BOOLEAN MetalContact =
                      MaterialA == SB_WIRE || MaterialA == SB_COPPER ||
                      MaterialA == SB_IRON || MaterialA == SB_GOLD ||
                      MaterialB == SB_WIRE || MaterialB == SB_COPPER ||
                      MaterialB == SB_IRON || MaterialB == SB_GOLD;
                      INT32 Divisor =
                      (MaterialA == SB_EMPTY || MaterialB == SB_EMPTY) ? 16 :
                      (MetalContact ? 4 : 8);
                      Transfer += Difference / Divisor;
                    }

                    INT32 Next = Current + Transfer;

                    /* Active sources hold their set temperature while transferring heat. */
                    UINT8 SourceMaterial = gSandboxCells[I];
                    if (SourceMaterial == SB_HEATER || SourceMaterial == SB_COOLER ||
                      SourceMaterial == SB_FIRE || SourceMaterial == SB_LAVA)
                      Next = SandboxSourceTemperature(SourceMaterial);

                    /* Slow ambient heat loss/gain models cooling to room temperature. */
                    if (SourceMaterial != SB_HEATER && SourceMaterial != SB_COOLER &&
                      SourceMaterial != SB_FIRE && SourceMaterial != SB_LAVA) {
                      if (Next > SANDBOX_AMBIENT_TEMP) Next--;
                      else if (Next < SANDBOX_AMBIENT_TEMP) Next++;
                      }

                      if (Next < SANDBOX_MIN_TEMP) Next = SANDBOX_MIN_TEMP;
                      if (Next > SANDBOX_MAX_TEMP) Next = SANDBOX_MAX_TEMP;
                      gSandboxTemperatureNext[I] = (INT16)Next;
                  }
                }

                for (UINTN I = 0; I < SANDBOX_GRID_W * SANDBOX_GRID_H; I++)
                  gSandboxTemperature[I] = gSandboxTemperatureNext[I];

                /* Temperature-driven melting, freezing, evaporation and ignition. */
                for (UINTN I = 0; I < SANDBOX_GRID_W * SANDBOX_GRID_H; I++) {
                  UINT8 Material = gSandboxCells[I];
                  INT16 T = gSandboxTemperature[I];

                  if (Material == SB_WATER) {
                    if (T >= 100) {
                      gSandboxCells[I] = SB_STEAM;
                      gSandboxTemperature[I] = (INT16)(T - 25);
                    } else if (T <= 0 && (SandboxRandom() & 7U) == 0) {
                      gSandboxCells[I] = SB_ICE;
                    }
                  } else if (Material == SB_STEAM && T < 100) {
                    gSandboxCells[I] = SB_WATER;
                  } else if (Material == SB_ICE || Material == SB_SNOW) {
                    if (T >= 1)
                      gSandboxCells[I] = SB_WATER;
                  } else if (Material == SB_WAX) {
                    if (T >= 65)
                      gSandboxCells[I] = SB_MOLTEN_WAX;
                  } else if (Material == SB_MOLTEN_WAX) {
                    if (T < 45)
                      gSandboxCells[I] = SB_WAX;
                  } else if (Material == SB_SUGAR) {
                    if (T >= 160 && (SandboxRandom() & 3U) == 0)
                      gSandboxCells[I] = SB_CARAMEL;
                  } else if (Material == SB_CARAMEL) {
                    if (T >= 280 && (SandboxRandom() & 7U) == 0)
                      gSandboxCells[I] = SB_CARBON;
                  } else if (Material == SB_GLASS) {
                    if (T >= 1400)
                      gSandboxCells[I] = SB_MOLTEN_GLASS;
                  } else if (Material == SB_MOLTEN_GLASS) {
                    if (T < 700)
                      gSandboxCells[I] = SB_GLASS;
                  } else if (Material == SB_IRON) {
                    if (T >= 1538)
                      gSandboxCells[I] = SB_MOLTEN_IRON;
                  } else if (Material == SB_MOLTEN_IRON) {
                    if (T < 1400)
                      gSandboxCells[I] = SB_IRON;
                  } else if (Material == SB_COPPER) {
                    if (T >= 1085)
                      gSandboxCells[I] = SB_MOLTEN_COPPER;
                  } else if (Material == SB_MOLTEN_COPPER) {
                    if (T < 1000)
                      gSandboxCells[I] = SB_COPPER;
                  } else if (Material == SB_GOLD) {
                    if (T >= 1064)
                      gSandboxCells[I] = SB_MOLTEN_GOLD;
                  } else if (Material == SB_MOLTEN_GOLD) {
                    if (T < 980)
                      gSandboxCells[I] = SB_GOLD;
                  } else if (Material == SB_WET_SPONGE && T >= 90) {
                    gSandboxCells[I] = SB_SPONGE;
                  } else if ((Material == SB_PAPER && T >= 230) ||
                    (Material == SB_WOOD && T >= 300) ||
                    (Material == SB_OIL && T >= 210) ||
                    (Material == SB_ALCOHOL && T >= 80) ||
                    (Material == SB_PLASTIC && T >= 300) ||
                    (Material == SB_RUBBER && T >= 280)) {
                    if ((SandboxRandom() & 15U) == 0)
                      gSandboxCells[I] = SB_FIRE;
                    }
                }
              }

              STATIC BOOLEAN SandboxIsElectricalNode(UINT8 Material) {
                return Material == SB_WIRE || Material == SB_LED ||
                Material == SB_RGB_LED || Material == SB_COPPER ||
                Material == SB_IRON || Material == SB_GOLD;
              }

              STATIC VOID SandboxUpdateElectrical(VOID) {
                const UINTN CellCount = SANDBOX_GRID_W * SANDBOX_GRID_H;

                for (UINTN I = 0; I < CellCount; I++) {
                  gSandboxPoweredCells[I] = FALSE;
                  gSandboxPowerVisited[I] = FALSE;
                }

                /* A battery powers every connected wire/LED/metal network it touches. */
                for (INT32 Y = 0; Y < SANDBOX_GRID_H; Y++) {
                  for (INT32 X = 0; X < SANDBOX_GRID_W; X++) {
                    UINTN BatteryIndex = (UINTN)Y * SANDBOX_GRID_W + X;
                    if (gSandboxCells[BatteryIndex] != SB_BATTERY)
                      continue;

                    for (INT32 D = 0; D < 4; D++) {
                      INT32 NX = X;
                      INT32 NY = Y;
                      if (D == 0) NX--;
                      else if (D == 1) NX++;
                      else if (D == 2) NY--;
                      else NY++;

                      if (NX < 0 || NX >= SANDBOX_GRID_W ||
                        NY < 0 || NY >= SANDBOX_GRID_H)
                        continue;

                      UINTN Start = (UINTN)NY * SANDBOX_GRID_W + NX;
                      if (!SandboxIsElectricalNode(gSandboxCells[Start]) ||
                        gSandboxPowerVisited[Start])
                        continue;

                      UINTN Head = 0;
                      UINTN Tail = 0;
                      gSandboxPowerQueue[Tail++] = (UINT16)Start;
                      gSandboxPowerVisited[Start] = TRUE;

                      while (Head < Tail) {
                        UINTN Current = gSandboxPowerQueue[Head++];
                        INT32 CX = (INT32)(Current % SANDBOX_GRID_W);
                        INT32 CY = (INT32)(Current / SANDBOX_GRID_W);
                        gSandboxPoweredCells[Current] = TRUE;

                        for (INT32 N = 0; N < 4; N++) {
                          INT32 TX = CX;
                          INT32 TY = CY;
                          if (N == 0) TX--;
                          else if (N == 1) TX++;
                          else if (N == 2) TY--;
                          else TY++;

                          if (TX < 0 || TX >= SANDBOX_GRID_W ||
                            TY < 0 || TY >= SANDBOX_GRID_H)
                            continue;

                          UINTN Next = (UINTN)TY * SANDBOX_GRID_W + TX;
                          if (gSandboxPowerVisited[Next] ||
                            !SandboxIsElectricalNode(gSandboxCells[Next]))
                            continue;

                          gSandboxPowerVisited[Next] = TRUE;
                          if (Tail < CellCount)
                            gSandboxPowerQueue[Tail++] = (UINT16)Next;
                        }
                      }
                    }
                  }
                }
              }

              STATIC VOID UpdateSandbox(VOID) {
                if (!gSandboxWin.IsVisible ||
                  gSandboxWin.IsMinimized ||
                  gSandboxPaused)
                  return;
                gSandboxTick++;

                /* Pass 1: sand, mud and water move downwards. */
                for (INT32 Y = SANDBOX_GRID_H - 1; Y >= 0; Y--) {
                  INT32 StartX = (SandboxRandom() & 1U)
                  ? 0 : SANDBOX_GRID_W - 1;
                  INT32 Step = (StartX == 0) ? 1 : -1;

                  for (INT32 N = 0; N < SANDBOX_GRID_W; N++) {
                    INT32 X = StartX + N * Step;
                    UINTN I = (UINTN)Y * SANDBOX_GRID_W + X;
                    SandboxReactAt(X, Y);
                    UINT8 Material = gSandboxCells[I];

                    if (SandboxIsPowder(Material)) {
                      if (Material == SB_MUD &&
                        SandboxRandom() % 3U != 0)
                        continue;

                      if (SandboxMove(X, Y, X, Y + 1, TRUE))
                        continue;

                      INT32 Side = (SandboxRandom() & 1U) ? -1 : 1;

                      if (SandboxMove(X, Y, X + Side, Y + 1, TRUE))
                        continue;

                      SandboxMove(X, Y, X - Side, Y + 1, TRUE);

                    } else if (Material == SB_OIL) {
                      /* Oil flows, but stays above water. */
                      if (SandboxMove(X, Y, X, Y + 1, FALSE))
                        continue;

                      INT32 Side =
                      (SandboxRandom() & 1U) ? -1 : 1;

                      if (SandboxMove(
                        X, Y, X + Side, Y + 1, FALSE))
                        continue;

                      if (SandboxMove(
                        X, Y, X - Side, Y + 1, FALSE))
                        continue;

                      if (SandboxMove(X, Y, X + Side, Y, FALSE))
                        continue;

                      SandboxMove(X, Y, X - Side, Y, FALSE);

                    } else if (Material == SB_ALCOHOL ||
                      Material == SB_VINEGAR || Material == SB_BRINE ||
                      Material == SB_SYRUP || Material == SB_SODA_SOLUTION ||
                      Material == SB_DILUTED_ALCOHOL ||
                      Material == SB_DILUTED_VINEGAR ||
                      Material == SB_MOLTEN_GLASS || Material == SB_MOLTEN_IRON ||
                      Material == SB_MOLTEN_COPPER || Material == SB_MOLTEN_GOLD ||
                      Material == SB_MOLTEN_WAX || Material == SB_CARAMEL ||
                      Material == SB_ASPHALT) {
                      if (SandboxMove(X, Y, X, Y + 1, FALSE))
                        continue;
                      INT32 Side = (SandboxRandom() & 1U) ? -1 : 1;
                      if (SandboxMove(X, Y, X + Side, Y + 1, FALSE))
                        continue;
                      if (SandboxMove(X, Y, X - Side, Y + 1, FALSE))
                        continue;
                      if (SandboxMove(X, Y, X + Side, Y, FALSE))
                        continue;
                      SandboxMove(X, Y, X - Side, Y, FALSE);

                      } else if (Material == SB_ACID) {
                        /* Acid turns into water when it contacts water. */
                        BOOLEAN Neutralized = FALSE;

                        for (INT32 D = 0; D < 4; D++) {
                          INT32 NX = X;
                          INT32 NY = Y;

                          if (D == 0) NX--;
                          else if (D == 1) NX++;
                          else if (D == 2) NY--;
                          else NY++;

                          if (NX < 0 || NX >= SANDBOX_GRID_W ||
                            NY < 0 || NY >= SANDBOX_GRID_H)
                            continue;

                          if (gSandboxCells[NY * SANDBOX_GRID_W + NX]
                            == SB_WATER) {
                            gSandboxCells[I] = SB_WATER;
                          Neutralized = TRUE;
                          break;
                            }
                        }

                        if (Neutralized)
                          continue;

                        /* Acid gradually dissolves nearby solids. */
                        BOOLEAN Ate = FALSE;

                        for (INT32 D = -1; D <= 1 && !Ate; D += 2) {
                          INT32 NX = X + D;

                          if (NX >= 0 && NX < SANDBOX_GRID_W) {
                            UINTN J =
                            (UINTN)Y * SANDBOX_GRID_W + NX;
                            UINT8 Other = gSandboxCells[J];

                            if ((Other == SB_SAND ||
                              Other == SB_MUD ||
                              Other == SB_WALL ||
                              Other == SB_STONE ||
                              Other == SB_ICE ||
                              Other == SB_PLANT) &&
                              SandboxRandom() % 3U == 0) {
                              gSandboxCells[J] = SB_EMPTY;
                            Ate = TRUE;
                              }
                          }

                          INT32 NY = Y + D;

                          if (!Ate &&
                            NY >= 0 && NY < SANDBOX_GRID_H) {
                            UINTN J =
                            (UINTN)NY * SANDBOX_GRID_W + X;
                          UINT8 Other = gSandboxCells[J];

                          if ((Other == SB_SAND ||
                            Other == SB_MUD ||
                            Other == SB_WALL ||
                            Other == SB_STONE ||
                            Other == SB_ICE ||
                            Other == SB_PLANT) &&
                            SandboxRandom() % 3U == 0) {
                            gSandboxCells[J] = SB_EMPTY;
                          Ate = TRUE;
                            }
                            }
                        }

                        if (SandboxMove(X, Y, X, Y + 1, FALSE))
                          continue;

                        INT32 Side =
                        (SandboxRandom() & 1U) ? -1 : 1;

                        if (SandboxMove(
                          X, Y, X + Side, Y + 1, FALSE))
                          continue;

                        if (SandboxMove(
                          X, Y, X - Side, Y + 1, FALSE))
                          continue;

                        if (SandboxMove(X, Y, X + Side, Y, FALSE))
                          continue;

                        SandboxMove(X, Y, X - Side, Y, FALSE);

                      } else if (Material == SB_LAVA) {
                        /* Lava reacts with water and ice. */
                        BOOLEAN Reacted = FALSE;

                        for (INT32 D = -1;
                             D <= 1 && !Reacted;
                        D += 2) {
                          INT32 NX = X + D;

                          if (NX >= 0 && NX < SANDBOX_GRID_W) {
                            UINTN J =
                            (UINTN)Y * SANDBOX_GRID_W + NX;

                            if (gSandboxCells[J] == SB_WATER) {
                              gSandboxCells[J] = SB_STEAM;
                              gSandboxCells[I] = SB_STONE;
                              Reacted = TRUE;
                            } else if (gSandboxCells[J] == SB_ICE) {
                              gSandboxCells[J] = SB_WATER;
                              gSandboxCells[I] = SB_STONE;
                              Reacted = TRUE;
                            } else if (gSandboxCells[J] == SB_SAND) {
                              gSandboxCells[J] = SB_STONE;
                            } else if (gSandboxCells[J] == SB_PLANT ||
                              gSandboxCells[J] == SB_OIL) {
                              gSandboxCells[J] = SB_FIRE;
                              }
                          }

                          INT32 NY = Y + D;

                          if (!Reacted &&
                            NY >= 0 && NY < SANDBOX_GRID_H) {
                            UINTN J =
                            (UINTN)NY * SANDBOX_GRID_W + X;

                          if (gSandboxCells[J] == SB_WATER) {
                            gSandboxCells[J] = SB_STEAM;
                            gSandboxCells[I] = SB_STONE;
                            Reacted = TRUE;
                          } else if (gSandboxCells[J] == SB_ICE) {
                            gSandboxCells[J] = SB_WATER;
                            gSandboxCells[I] = SB_STONE;
                            Reacted = TRUE;
                          } else if (gSandboxCells[J] == SB_SAND) {
                            gSandboxCells[J] = SB_STONE;
                          } else if (gSandboxCells[J] == SB_PLANT ||
                            gSandboxCells[J] == SB_OIL) {
                            gSandboxCells[J] = SB_FIRE;
                            }
                            }
                        }

                        if (Reacted)
                          continue;

                        /* Lava is slower than ordinary liquids. */
                        if (SandboxRandom() % 3U != 0)
                          continue;

                        if (SandboxMove(X, Y, X, Y + 1, FALSE))
                          continue;

                        INT32 Side =
                        (SandboxRandom() & 1U) ? -1 : 1;

                        if (SandboxMove(
                          X, Y, X + Side, Y + 1, FALSE))
                          continue;

                        if (SandboxMove(
                          X, Y, X - Side, Y + 1, FALSE))
                          continue;

                        if (SandboxMove(X, Y, X + Side, Y, FALSE))
                          continue;

                        SandboxMove(X, Y, X - Side, Y, FALSE);

                      } else if (Material == SB_PLANT) {
                        /* Plants grow when water is nearby. */
                        BOOLEAN HasWater = FALSE;

                        for (INT32 D = -1; D <= 1; D += 2) {
                          INT32 NX = X + D;
                          INT32 NY = Y + D;

                          if (NX >= 0 && NX < SANDBOX_GRID_W) {
                            UINT8 Neighbor =
                            gSandboxCells[Y * SANDBOX_GRID_W + NX];
                            if (Neighbor == SB_WATER || Neighbor == SB_MUD)
                              HasWater = TRUE;
                          }

                          if (NY >= 0 && NY < SANDBOX_GRID_H) {
                            UINT8 Neighbor =
                            gSandboxCells[NY * SANDBOX_GRID_W + X];
                            if (Neighbor == SB_WATER || Neighbor == SB_MUD)
                              HasWater = TRUE;
                          }
                        }

                        if (HasWater &&
                          SandboxRandom() % 8U == 0) {
                          if (Y > 0 &&
                            gSandboxCells[I - SANDBOX_GRID_W]
                            == SB_EMPTY) {
                            gSandboxCells[I - SANDBOX_GRID_W]
                            = SB_PLANT;
                            } else {
                              INT32 Side =
                              (SandboxRandom() & 1U) ? -1 : 1;
                              INT32 NX = X + Side;

                              if (NX >= 0 && NX < SANDBOX_GRID_W &&
                                gSandboxCells[
                                  Y * SANDBOX_GRID_W + NX
                                ] == SB_EMPTY) {
                                gSandboxCells[
                                  Y * SANDBOX_GRID_W + NX
                                ] = SB_PLANT;
                                }
                            }
                          }

                      } else if (Material == SB_ICE) {
                        /* Ice melts near heat and floats upward in water. */
                        BOOLEAN Melted = FALSE;

                        for (INT32 D = 0; D < 4; D++) {
                          INT32 NX = X;
                          INT32 NY = Y;

                          if (D == 0) NX--;
                          else if (D == 1) NX++;
                          else if (D == 2) NY--;
                          else NY++;

                          if (NX < 0 || NX >= SANDBOX_GRID_W ||
                            NY < 0 || NY >= SANDBOX_GRID_H)
                            continue;

                          UINT8 Other =
                          gSandboxCells[NY * SANDBOX_GRID_W + NX];

                          if (Other == SB_FIRE || Other == SB_LAVA) {
                            gSandboxCells[I] = SB_WATER;
                            Melted = TRUE;
                            break;
                          }
                        }

                        if (Melted)
                          continue;

                        /* Ice placed under water rises to the surface. */
                        if (Y > 0 &&
                          gSandboxCells[I - SANDBOX_GRID_W] == SB_WATER) {
                          gSandboxCells[I - SANDBOX_GRID_W] = SB_ICE;
                        gSandboxCells[I] = SB_WATER;
                        continue;
                          }

                          /* Ice falls through empty space. */
                          if (SandboxMove(X, Y, X, Y + 1, FALSE))
                            continue;

                        INT32 Side =
                        (SandboxRandom() & 1U) ? -1 : 1;

                        if (SandboxMove(
                          X, Y, X + Side, Y + 1, FALSE))
                          continue;

                        SandboxMove(
                          X, Y, X - Side, Y + 1, FALSE
                        );

                      } else if (Material == SB_WATER) {
                        BOOLEAN Reacted = FALSE;

                        for (INT32 D = -1; D <= 1 && !Reacted; D += 2) {
                          INT32 NY = Y + D;

                          if (NY >= 0 && NY < SANDBOX_GRID_H &&
                            gSandboxCells[NY * SANDBOX_GRID_W + X] == SB_FIRE) {
                            gSandboxCells[NY * SANDBOX_GRID_W + X] = SB_SMOKE;
                          gSandboxCells[I] = SB_STEAM;
                          Reacted = TRUE;
                            }

                            INT32 NX = X + D;

                            if (!Reacted && NX >= 0 && NX < SANDBOX_GRID_W &&
                              gSandboxCells[Y * SANDBOX_GRID_W + NX] == SB_FIRE) {
                              gSandboxCells[Y * SANDBOX_GRID_W + NX] = SB_SMOKE;
                            gSandboxCells[I] = SB_STEAM;
                            Reacted = TRUE;
                              }
                        }

                        if (Reacted)
                          continue;

                        if (SandboxMove(X, Y, X, Y + 1, FALSE))
                          continue;

                        INT32 Side = (SandboxRandom() & 1U) ? -1 : 1;

                        if (SandboxMove(X, Y, X + Side, Y + 1, FALSE))
                          continue;

                        if (SandboxMove(X, Y, X - Side, Y + 1, FALSE))
                          continue;

                        if (SandboxMove(X, Y, X + Side, Y, FALSE))
                          continue;

                        SandboxMove(X, Y, X - Side, Y, FALSE);
                      }
                  }
                }

                /* Pass 2: fire, steam and smoke rise or dissipate. */
                for (INT32 Y = 0; Y < SANDBOX_GRID_H; Y++) {
                  for (INT32 X = 0; X < SANDBOX_GRID_W; X++) {
                    UINTN I = (UINTN)Y * SANDBOX_GRID_W + X;
                    UINT8 Material = gSandboxCells[I];

                    if (Material == SB_FIRE) {
                      /* Find water next to the flame. */
                      BOOLEAN Reacted = FALSE;

                      for (INT32 D = -1; D <= 1 && !Reacted; D += 2) {
                        INT32 NY = Y + D;

                        if (NY >= 0 && NY < SANDBOX_GRID_H &&
                          gSandboxCells[NY * SANDBOX_GRID_W + X] == SB_WATER) {
                          gSandboxCells[NY * SANDBOX_GRID_W + X] = SB_STEAM;
                        gSandboxCells[I] = SB_SMOKE;
                        Reacted = TRUE;
                          }

                          INT32 NX = X + D;

                          if (!Reacted && NX >= 0 && NX < SANDBOX_GRID_W &&
                            gSandboxCells[Y * SANDBOX_GRID_W + NX] == SB_WATER) {
                            gSandboxCells[Y * SANDBOX_GRID_W + NX] = SB_STEAM;
                          gSandboxCells[I] = SB_SMOKE;
                          Reacted = TRUE;
                            }
                      }

                      if (!Reacted) {
                        for (INT32 D = -1; D <= 1; D += 2) {
                          INT32 NX = X + D;

                          if (NX >= 0 && NX < SANDBOX_GRID_W) {
                            UINTN J =
                            (UINTN)Y * SANDBOX_GRID_W + NX;

                            if (gSandboxCells[J] == SB_OIL)
                              gSandboxCells[J] = SB_FIRE;
                            else if (gSandboxCells[J] == SB_PLANT)
                              gSandboxCells[J] = SB_SMOKE;
                            else if (gSandboxCells[J] == SB_ICE)
                              gSandboxCells[J] = SB_WATER;
                          }

                          INT32 NY = Y + D;

                          if (NY >= 0 && NY < SANDBOX_GRID_H) {
                            UINTN J =
                            (UINTN)NY * SANDBOX_GRID_W + X;

                            if (gSandboxCells[J] == SB_OIL)
                              gSandboxCells[J] = SB_FIRE;
                            else if (gSandboxCells[J] == SB_PLANT)
                              gSandboxCells[J] = SB_SMOKE;
                            else if (gSandboxCells[J] == SB_ICE)
                              gSandboxCells[J] = SB_WATER;
                          }
                        }
                      }

                      if (Reacted)
                        continue;

                      if (SandboxRandom() % 10U == 0) {
                        gSandboxCells[I] = SB_SMOKE;
                        continue;
                      }

                      if (Y == 0)
                        continue;

                      UINTN Above = I - SANDBOX_GRID_W;

                      if (gSandboxCells[Above] == SB_EMPTY) {
                        gSandboxCells[Above] = SB_FIRE;
                        gSandboxCells[I] = SB_EMPTY;
                      }

                    } else if (SandboxIsGas(Material)) {
                      UINT32 Chance = SandboxRandom();
                      if ((Material == SB_STEAM && Chance % 24U == 0) ||
                        (Material == SB_SMOKE && Chance % 12U == 0) ||
                        (Material == SB_FOG && Chance % 48U == 0) ||
                        (Material == SB_BUBBLES && Chance % 20U == 0) ||
                        (Material == SB_FOAM && Chance % 40U == 0) ||
                        (Material == SB_SULFUR_DIOXIDE && Chance % 18U == 0) ||
                        (Material == SB_CARBON_MONOXIDE && Chance % 22U == 0)) {
                        gSandboxCells[I] = SB_EMPTY;
                      continue;
                        }

                        if ((Material == SB_CARBON_DIOXIDE ||
                          Material == SB_SULFUR_DIOXIDE) &&
                          Y < SANDBOX_GRID_H - 1) {
                          UINTN Below = I + SANDBOX_GRID_W;
                        if (gSandboxCells[Below] == SB_EMPTY) {
                          gSandboxCells[Below] = Material;
                          gSandboxCells[I] = SB_EMPTY;
                          continue;
                        }
                          } else if (Y > 0) {
                            UINTN Above = I - SANDBOX_GRID_W;
                            if (gSandboxCells[Above] == SB_EMPTY) {
                              gSandboxCells[Above] = Material;
                              gSandboxCells[I] = SB_EMPTY;
                              continue;
                            }
                          }

                          INT32 Side = (Chance & 1U) ? -1 : 1;
                          INT32 NX = X + Side;
                          if (NX >= 0 && NX < SANDBOX_GRID_W &&
                            gSandboxCells[Y * SANDBOX_GRID_W + NX] == SB_EMPTY) {
                            gSandboxCells[Y * SANDBOX_GRID_W + NX] = Material;
                          gSandboxCells[I] = SB_EMPTY;
                            }
                    }
                    /* Dense solids and building materials remain stationary. */
                  }
                }

                SandboxUpdateThermal();
                SandboxUpdateElectrical();
              }

              VOID RenderSandbox(UEFI_WINDOW *Win) {
                DrawWindowTitleBar(Win);
                SandboxEnsureThermal();

                INT32 X = Win->X + 12;
                INT32 PaletteY = Win->Y + 34;
                INT32 ButtonW = 100;
                INT32 ButtonH = 20;
                INT32 GapX = 5;
                INT32 GapY = 3;

                for (UINTN Slot = 0; Slot < SANDBOX_PAGE_SIZE; Slot++) {
                  UINTN PaletteIndex = gSandboxPage * SANDBOX_PAGE_SIZE + Slot;
                  if (PaletteIndex >= SANDBOX_MATERIAL_COUNT)
                    continue;
                  UINT8 Material = gSandboxPaletteMaterials[PaletteIndex];
                  INT32 Col = (INT32)(Slot % 5U);
                  INT32 Row = (INT32)(Slot / 5U);
                  INT32 BX = X + Col * (ButtonW + GapX);
                  INT32 BY = PaletteY + Row * (ButtonH + GapY);
                  UINT32 Color = SandboxMaterialColor((UINT8)Material, -1, -1);
                  if (gSandboxTool == Material)
                    Color = RGB(37,99,235);
                  else
                    Color = RGB(
                      ((Color >> 16) & 0xFFU) / 3U + 24U,
                                ((Color >> 8) & 0xFFU) / 3U + 24U,
                                (Color & 0xFFU) / 3U + 24U
                    );
                  DrawButton(BX, BY, ButtonW, ButtonH,
                             SandboxMaterialName((UINT8)Material), Color, COLOR_TEXT);
                }

                INT32 ControlY = Win->Y + 105;
                DrawButton(X, ControlY, 76, 20, L"Erase",
                           gSandboxTool == SB_EMPTY ? RGB(190,65,100) : COLOR_TOOLBAR_BG,
                           COLOR_TEXT);
                DrawButton(X+82, ControlY, 76, 20, L"Previous",
                           COLOR_TOOLBAR_BG, COLOR_TEXT);
                CHAR16 PageLabel[24];
                UnicodeSPrint(PageLabel, sizeof(PageLabel), L"Page %d/%d",
                              (INT32)gSandboxPage + 1, SANDBOX_PAGE_COUNT);
                DrawButton(X+164, ControlY, 76, 20, PageLabel,
                           NEW_APP_COLOR_PANEL, COLOR_TEXT);
                DrawButton(X+246, ControlY, 76, 20, L"Next",
                           COLOR_TOOLBAR_BG, COLOR_TEXT);
                DrawButton(X+328, ControlY, 76, 20,
                           gSandboxPaused ? L"Resume" : L"Pause",
                           NEW_APP_COLOR_ACCENT, COLOR_TEXT);
                DrawButton(X+410, ControlY, 76, 20, L"Clear",
                           COLOR_BTN_CLOSE, COLOR_TEXT);

                INT32 CanvasX = Win->X + 12;
                INT32 CanvasY = Win->Y + 134;
                INT32 CanvasW = SANDBOX_GRID_W * SANDBOX_CELL_SIZE;
                INT32 CanvasH = SANDBOX_GRID_H * SANDBOX_CELL_SIZE;
                DrawRect(CanvasX, CanvasY, CanvasW, CanvasH, RGB(8,12,20));

                for (INT32 Y = 0; Y < SANDBOX_GRID_H; Y++) {
                  for (INT32 XX = 0; XX < SANDBOX_GRID_W; XX++) {
                    UINTN CellIndex = (UINTN)Y * SANDBOX_GRID_W + XX;
                    UINT8 Material = gSandboxCells[CellIndex];
                    if (Material == SB_EMPTY)
                      continue;
                    UINT32 Color = SandboxMaterialColor(Material, XX, Y);
                    Color = SandboxTemperatureTint(Color, gSandboxTemperature[CellIndex]);
                    DrawRect(
                      CanvasX + XX * SANDBOX_CELL_SIZE,
                      CanvasY + Y * SANDBOX_CELL_SIZE,
                      SANDBOX_CELL_SIZE,
                      SANDBOX_CELL_SIZE,
                      Color
                    );
                  }
                }

                DrawString(
                  gSandboxPaused ? L"PAUSED - choose a material and draw" :
                  L"Heat/cold transfer | Battery + wire powers LEDs",
                  X, Win->Y + Win->H - 24, COLOR_TEXT
                );
              }

              BOOLEAN InputSandbox(
                UEFI_WINDOW *Win,
                INT32 MX,
                INT32 MY,
                BOOLEAN Click,
                BOOLEAN Last
              ) {
                INT32 X = Win->X + 12;
                INT32 PaletteY = Win->Y + 34;
                INT32 ButtonW = 100;
                INT32 ButtonH = 20;
                INT32 GapX = 5;
                INT32 GapY = 3;
                INT32 ControlY = Win->Y + 105;

                if (Click && !Last) {
                  SandboxEnsureThermal();
                  for (UINTN Slot = 0; Slot < SANDBOX_PAGE_SIZE; Slot++) {
                    UINTN PaletteIndex = gSandboxPage * SANDBOX_PAGE_SIZE + Slot;
                    if (PaletteIndex >= SANDBOX_MATERIAL_COUNT)
                      continue;
                    UINT8 Material = gSandboxPaletteMaterials[PaletteIndex];
                    INT32 Col = (INT32)(Slot % 5U);
                    INT32 Row = (INT32)(Slot / 5U);
                    INT32 BX = X + Col * (ButtonW + GapX);
                    INT32 BY = PaletteY + Row * (ButtonH + GapY);
                    if (IsInRect(MX, MY, BX, BY, ButtonW, ButtonH)) {
                      gSandboxTool = Material;
                      return TRUE;
                    }
                  }

                  if (IsInRect(MX, MY, X, ControlY, 76, 20)) {
                    gSandboxTool = SB_EMPTY;
                    return TRUE;
                  }
                  if (IsInRect(MX, MY, X+82, ControlY, 76, 20)) {
                    gSandboxPage = (gSandboxPage + SANDBOX_PAGE_COUNT - 1) % SANDBOX_PAGE_COUNT;
                    gSandboxTool = gSandboxPaletteMaterials[gSandboxPage * SANDBOX_PAGE_SIZE];
                    return TRUE;
                  }
                  if (IsInRect(MX, MY, X+246, ControlY, 76, 20)) {
                    gSandboxPage = (gSandboxPage + 1) % SANDBOX_PAGE_COUNT;
                    gSandboxTool = gSandboxPaletteMaterials[gSandboxPage * SANDBOX_PAGE_SIZE];
                    return TRUE;
                  }
                  if (IsInRect(MX, MY, X+328, ControlY, 76, 20)) {
                    gSandboxPaused = !gSandboxPaused;
                    return TRUE;
                  }
                  if (IsInRect(MX, MY, X+410, ControlY, 76, 20)) {
                    for (UINTN I = 0; I < SANDBOX_GRID_W * SANDBOX_GRID_H; I++) {
                      gSandboxCells[I] = SB_EMPTY;
                      gSandboxTemperature[I] = SANDBOX_AMBIENT_TEMP;
                    }
                    SandboxUpdateElectrical();
                    return TRUE;
                  }
                }

                INT32 CanvasX = Win->X + 12;
                INT32 CanvasY = Win->Y + 134;
                INT32 CanvasW = SANDBOX_GRID_W * SANDBOX_CELL_SIZE;
                INT32 CanvasH = SANDBOX_GRID_H * SANDBOX_CELL_SIZE;

                if (Click && IsInRect(MX, MY, CanvasX, CanvasY, CanvasW, CanvasH)) {
                  INT32 GX = (MX - CanvasX) / SANDBOX_CELL_SIZE;
                  INT32 GY = (MY - CanvasY) / SANDBOX_CELL_SIZE;
                  for (INT32 DY = 0; DY < 2; DY++) {
                    for (INT32 DX = 0; DX < 2; DX++) {
                      INT32 PX = GX + DX;
                      INT32 PY = GY + DY;
                      if (PX < 0 || PX >= SANDBOX_GRID_W ||
                        PY < 0 || PY >= SANDBOX_GRID_H)
                        continue;
                      UINTN CellIndex = (UINTN)PY * SANDBOX_GRID_W + PX;
                      gSandboxCells[CellIndex] = gSandboxTool;
                      gSandboxTemperature[CellIndex] =
                      SandboxSourceTemperature(gSandboxTool);
                    }
                  }
                  SandboxUpdateElectrical();
                  return TRUE;
                }
                return FALSE;
              }

              VOID RenderEditor(UEFI_WINDOW *Win) {
                DrawWindowTitleBar(Win);
                INT32 WinY=Win->Y+26,MenuH=22;
                DrawRect(Win->X,WinY,Win->W,MenuH,COLOR_TITLE_ACTIVE);
                DrawString(L"File",Win->X+10,WinY+5,COLOR_TEXT);
                DrawString(L"Edit",Win->X+60,WinY+5,COLOR_TEXT);
                DrawString(L"View",Win->X+110,WinY+5,COLOR_TEXT);
                INT32 CanvasX=Win->X+6,CanvasY=WinY+MenuH+6;
                INT32 MinimapW=gShowMinimap?45:0;
                INT32 CanvasW=Win->W-12-MinimapW;
                INT32 CanvasH=Win->H-26-MenuH-12;
                DrawRect(CanvasX,CanvasY,CanvasW,CanvasH,COLOR_CANVAS);
                if (gShowMinimap) {
                  INT32 MiniX=CanvasX+CanvasW+2,MiniY=CanvasY+4,MiniLineX=MiniX+4;
                  DrawRect(MiniX,CanvasY,MinimapW-2,CanvasH,COLOR_MINIMAP_BG);
                  for (UINTN i=0;i<gTextLen;i++) {
                    if (gTextBuffer[i]==L'\n') {
                      MiniY+=3; MiniLineX=MiniX+4;
                      if (MiniY>=CanvasY+CanvasH-4) break;
                      continue;
                    }
                    FastDrawPixel(MiniLineX++,MiniY,RGB(148,163,184));
                    if (MiniLineX>=MiniX+MinimapW-6) { MiniY+=3; MiniLineX=MiniX+4; }
                  }
                }
                INT32 CurX = CanvasX + 6;
                INT32 CurY = CanvasY + 6;

                BOOLEAN CodeMode = EditorHlIsCodeFile();
                BOOLEAN HashComments = EditorHlHashComments();
                BOOLEAN HtmlComments = EditorHlHtmlComments();
                BOOLEAN DashComments = EditorHlDashComments();

                BOOLEAN InLineComment = FALSE;
                BOOLEAN InBlockComment = FALSE;
                BOOLEAN InHtmlComment = FALSE;
                BOOLEAN Escaped = FALSE;
                CHAR16 StringQuote = 0;

                for (UINTN I = 0; I < gTextLen; ) {
                  CHAR16 Ch = gTextBuffer[I];

                  if (Ch == L'\n') {
                    CurX = CanvasX + 6;
                    CurY += CharH() + 4;
                    I++;

                    InLineComment = FALSE;

                    if (StringQuote != 0 && !Escaped)
                      StringQuote = 0;

                    Escaped = FALSE;

                    if (CurY + CharH() + 4 >= CanvasY + CanvasH)
                      break;

                    continue;
                  }

                  if (!CodeMode) {
                    EditorHlDrawChar(
                      Ch, COLOR_TEXT, &CurX, &CurY, CanvasX, CanvasW
                    );
                    I++;
                    continue;
                  }

                  /* A line comment continues up to the next newline. */
                  if (InLineComment) {
                    EditorHlDrawChar(
                      Ch, RGB(100,116,139),
                                     &CurX, &CurY, CanvasX, CanvasW
                    );
                    I++;
                    continue;
                  }

                  /* HTML/XML comments: <!-- ... --> */
                  if (InHtmlComment) {
                    if (Ch == L'-' && I + 2 < gTextLen &&
                      gTextBuffer[I + 1] == L'-' &&
                      gTextBuffer[I + 2] == L'>') {

                      for (UINTN K = 0; K < 3; K++) {
                        EditorHlDrawChar(
                          gTextBuffer[I + K], RGB(100,116,139),
                                         &CurX, &CurY, CanvasX, CanvasW
                        );
                      }

                      I += 3;
                      InHtmlComment = FALSE;
                      continue;
                      }

                      EditorHlDrawChar(
                        Ch, RGB(100,116,139),
                                       &CurX, &CurY, CanvasX, CanvasW
                      );
                      I++;
                      continue;
                  }

                  /* Handle the contents of a C-style block comment. */
                  if (InBlockComment) {
                    if (Ch == L'*' && I + 1 < gTextLen &&
                      gTextBuffer[I + 1] == L'/') {

                      EditorHlDrawChar(
                        L'*', RGB(100,116,139),
                                       &CurX, &CurY, CanvasX, CanvasW
                      );
                    EditorHlDrawChar(
                      L'/', RGB(100,116,139),
                                     &CurX, &CurY, CanvasX, CanvasW
                    );

                    I += 2;
                    InBlockComment = FALSE;
                    continue;
                      }

                      EditorHlDrawChar(
                        Ch, RGB(100,116,139),
                                       &CurX, &CurY, CanvasX, CanvasW
                      );
                      I++;
                      continue;
                  }

                  /* Strings use double quotes, single quotes or backticks. */
                  if (StringQuote != 0) {
                    EditorHlDrawChar(
                      Ch, RGB(234,179,8),
                                     &CurX, &CurY, CanvasX, CanvasW
                    );

                    if (Escaped) {
                      Escaped = FALSE;
                    } else if (Ch == L'\\') {
                      Escaped = TRUE;
                    } else if (Ch == StringQuote) {
                      StringQuote = 0;
                    }

                    I++;
                    continue;
                  }

                  /* Start HTML/XML comment. */
                  if (HtmlComments && Ch == L'<' &&
                    I + 3 < gTextLen &&
                    gTextBuffer[I + 1] == L'!' &&
                    gTextBuffer[I + 2] == L'-' &&
                    gTextBuffer[I + 3] == L'-') {

                    for (UINTN K = 0; K < 4; K++) {
                      EditorHlDrawChar(
                        gTextBuffer[I + K], RGB(100,116,139),
                                       &CurX, &CurY, CanvasX, CanvasW
                      );
                    }

                    I += 4;
                    InHtmlComment = TRUE;
                    continue;
                    }

                    /* Detect the start of a line comment or block comment. */
                    if (Ch == L'/' && I + 1 < gTextLen) {
                      if (gTextBuffer[I + 1] == L'/') {
                        InLineComment = TRUE;
                        continue;
                      }

                      if (gTextBuffer[I + 1] == L'*') {
                        EditorHlDrawChar(
                          L'/', RGB(100,116,139),
                                         &CurX, &CurY, CanvasX, CanvasW
                        );
                        EditorHlDrawChar(
                          L'*', RGB(100,116,139),
                                         &CurX, &CurY, CanvasX, CanvasW
                        );

                        I += 2;
                        InBlockComment = TRUE;
                        continue;
                      }
                    }

                    /* Python/shell-style # comments. */
                    if (Ch == L'#' && HashComments) {
                      InLineComment = TRUE;
                      continue;
                    }

                    /* SQL/Lua-style -- comments. */
                    if (Ch == L'-' && I + 1 < gTextLen &&
                      gTextBuffer[I + 1] == L'-' && DashComments) {
                      InLineComment = TRUE;
                    continue;
                      }

                      if (Ch == L'"' || Ch == L'\'' || Ch == L'`') {
                        StringQuote = Ch;
                        Escaped = FALSE;

                        EditorHlDrawChar(
                          Ch, RGB(234,179,8),
                                         &CurX, &CurY, CanvasX, CanvasW
                        );
                        I++;
                        continue;
                      }

                      /* Highlight numeric tokens. */
                      if (Ch >= L'0' && Ch <= L'9') {
                        UINTN Start = I;

                        while (I < gTextLen) {
                          Ch = gTextBuffer[I];

                          BOOLEAN IsNumberChar =
                          (Ch >= L'0' && Ch <= L'9') ||
                          (Ch >= L'a' && Ch <= L'z') ||
                          (Ch >= L'A' && Ch <= L'Z') ||
                          Ch == L'.' || Ch == L'_';

                          if (!IsNumberChar)
                            break;

                          I++;
                        }

                        for (UINTN K = Start; K < I; K++) {
                          EditorHlDrawChar(
                            gTextBuffer[K], RGB(56,189,248),
                                           &CurX, &CurY, CanvasX, CanvasW
                          );
                        }

                        continue;
                      }

                      /* Highlight identifier/keyword tokens. */
                      BOOLEAN IsWordStart =
                      (Ch >= L'a' && Ch <= L'z') ||
                      (Ch >= L'A' && Ch <= L'Z') ||
                      Ch == L'_';

                      if (IsWordStart) {
                        UINTN Start = I;
                        UINTN WordLen = 0;
                        CHAR16 Word[96];

                        while (I < gTextLen) {
                          Ch = gTextBuffer[I];

                          BOOLEAN IsWordChar =
                          (Ch >= L'a' && Ch <= L'z') ||
                          (Ch >= L'A' && Ch <= L'Z') ||
                          (Ch >= L'0' && Ch <= L'9') ||
                          Ch == L'_';

                          if (!IsWordChar)
                            break;

                          if (WordLen < 95)
                            Word[WordLen++] = Ch;

                          I++;
                        }

                        Word[WordLen] = L'\0';

                        UINT32 WordColor = EditorHlWordColor(Word);

                        /* Do not color truncated, overly long identifiers. */
                        if (I - Start > 95)
                          WordColor = COLOR_TEXT;

                        for (UINTN K = Start; K < I; K++) {
                          EditorHlDrawChar(
                            gTextBuffer[K], WordColor,
                            &CurX, &CurY, CanvasX, CanvasW
                          );
                        }

                        continue;
                      }

                      EditorHlDrawChar(
                        Ch, COLOR_TEXT, &CurX, &CurY, CanvasX, CanvasW
                      );
                      I++;
                }

                DrawRect(CurX, CurY, CharW(), CharH() + 2, COLOR_CURSOR);
                if (gEditorMenuState==EDITOR_MENU_FILE) {
                  DrawRect(Win->X+5,WinY+MenuH,100,45,COLOR_MENU_BG);
                  DrawString(L"Save As...",Win->X+10,WinY+MenuH+6,COLOR_TEXT);
                  DrawString(L"Open...",Win->X+10,WinY+MenuH+24,COLOR_TEXT);
                } else if (gEditorMenuState==EDITOR_MENU_EDIT) {
                  DrawRect(Win->X+55,WinY+MenuH,130,28,COLOR_MENU_BG);
                  DrawString(L"Find & Replace",Win->X+60,WinY+MenuH+8,COLOR_TEXT);
                } else if (gEditorMenuState==EDITOR_MENU_VIEW) {
                  DrawRect(Win->X+105,WinY+MenuH,120,50,COLOR_MENU_BG);
                  DrawString(gWordWrap?L"[x] WordWrap":L"[ ] WordWrap",Win->X+110,WinY+MenuH+6,COLOR_TEXT);
                  DrawString(gShowMinimap?L"[x] Minimap":L"[ ] Minimap",Win->X+110,WinY+MenuH+26,COLOR_TEXT);
                }
              }

              BOOLEAN InputEditor(UEFI_WINDOW *Win,INT32 MX,INT32 MY,BOOLEAN Click,BOOLEAN Last) {
                INT32 WinY=Win->Y+26,MenuH=22;
                if (Click && !Last && IsInRect(MX,MY,Win->X,WinY,Win->W,MenuH)) {
                  if (IsInRect(MX,MY,Win->X+10,WinY,40,MenuH))
                    gEditorMenuState=(gEditorMenuState==EDITOR_MENU_FILE)?EDITOR_MENU_NONE:EDITOR_MENU_FILE;
                  else if (IsInRect(MX,MY,Win->X+60,WinY,40,MenuH))
                    gEditorMenuState=(gEditorMenuState==EDITOR_MENU_EDIT)?EDITOR_MENU_NONE:EDITOR_MENU_EDIT;
                  else if (IsInRect(MX,MY,Win->X+110,WinY,40,MenuH))
                    gEditorMenuState=(gEditorMenuState==EDITOR_MENU_VIEW)?EDITOR_MENU_NONE:EDITOR_MENU_VIEW;
                  else gEditorMenuState=EDITOR_MENU_NONE;
                  return TRUE;
                }
                if (Click && !Last && gEditorMenuState!=EDITOR_MENU_NONE) {
                  if (gEditorMenuState==EDITOR_MENU_FILE) {
                    if (IsInRect(MX,MY,Win->X+5,WinY+MenuH,100,22)) {
                      FileDialogOpen(FILEDLG_SAVE, FD_P_EDITOR_SAVE);
                    } else if (IsInRect(MX,MY,Win->X+5,WinY+MenuH+22,100,22)) {
                      FileDialogOpen(FILEDLG_OPEN, FD_P_EDITOR_LOAD);
                    }
                  } else if (gEditorMenuState==EDITOR_MENU_EDIT) {
                    if (IsInRect(MX,MY,Win->X+55,WinY+MenuH,130,28)) {
                      gFindWin.IsVisible=TRUE; gFindWin.IsMinimized=FALSE;
                      BringToFront(&gFindWin);
                    }
                  } else if (gEditorMenuState==EDITOR_MENU_VIEW) {
                    if (IsInRect(MX,MY,Win->X+105,WinY+MenuH,120,20)) gWordWrap=!gWordWrap;
                    else if (IsInRect(MX,MY,Win->X+105,WinY+MenuH+20,120,24)) gShowMinimap=!gShowMinimap;
                  }
                  gEditorMenuState=EDITOR_MENU_NONE;
                  return TRUE;
                }
                return FALSE;
              }

              VOID RotateCanvasCW(VOID) {
                UINT32 Temp[PAINT_W*PAINT_H];
                for (INT32 y=0;y<PAINT_H;y++) for (INT32 x=0;x<PAINT_W;x++)
                  Temp[x*PAINT_H+(PAINT_H-1-y)]=gPaintCanvas[y*PAINT_W+x];
                for (INT32 y=0;y<PAINT_H;y++) for (INT32 x=0;x<PAINT_W;x++)
                  gPaintCanvas[y*PAINT_W+x]=Temp[y*PAINT_W+x];
              }

              VOID DrawCanvasShape(INT32 Cx,INT32 Cy,PAINT_TOOL Tool) {
                if (Tool==TOOL_SQUARE) {
                  for (INT32 dy=-10;dy<=10;dy++) for (INT32 dx=-10;dx<=10;dx++) {
                    if (!(dx==-10 || dx==10 || dy==-10 || dy==10)) continue;
                    INT32 px=Cx+dx,py=Cy+dy;
                    if (px>=0&&px<PAINT_W&&py>=0&&py<PAINT_H) gPaintCanvas[py*PAINT_W+px]=gCurrentColor;
                  }
                } else if (Tool==TOOL_CIRCLE) {
                  for (INT32 dy=-10;dy<=10;dy++) for (INT32 dx=-10;dx<=10;dx++) {
                    INT32 d2 = dx*dx + dy*dy;
                    if (d2 < 81 || d2 > 100) continue;
                    INT32 px=Cx+dx,py=Cy+dy;
                    if (px>=0&&px<PAINT_W&&py>=0&&py<PAINT_H) gPaintCanvas[py*PAINT_W+px]=gCurrentColor;
                  }
                } else if (Tool==TOOL_TRIANGLE) {
                  for (INT32 dy=0;dy<=16;dy++) {
                    INT32 HalfW=dy/2;
                    for (INT32 dx=-HalfW;dx<=HalfW;dx++) {
                      if (!(dx==-HalfW || dx==HalfW || dy==16)) continue;
                      INT32 px=Cx+dx,py=Cy-8+dy;
                      if (px>=0&&px<PAINT_W&&py>=0&&py<PAINT_H) gPaintCanvas[py*PAINT_W+px]=gCurrentColor;
                    }
                  }
                }
              }

              VOID RenderPaint(UEFI_WINDOW *Win) {
                DrawWindowTitleBar(Win);
                INT32 CanvasX=Win->X+8,CanvasY=Win->Y+34;
                DrawRect(CanvasX,CanvasY,Win->W-16,44,COLOR_TOOLBAR_BG);
                for (INT32 i=0;i<16;i++) {
                  INT32 px=CanvasX+6+(i%8)*18;
                  INT32 py=CanvasY+4+(i/8)*18;
                  DrawRect(px,py,16,16,g16Palette[i]);
                  if (gCurrentColor==g16Palette[i]) {
                    DrawRect(px,py,16,2,RGB(255,255,255));
                    DrawRect(px,py+14,16,2,RGB(255,255,255));
                  }
                }
                CONST CHAR16 *ToolLabels[]={L"Pencil",L"Brush",L"Square",L"Circle",L"Tri",L"Font",L"Pan",L"Move"};
                INT32 ToolStartX=CanvasX+155;
                for (INT32 i=0;i<8;i++) {
                  INT32 tx=ToolStartX+(i%4)*48;
                  INT32 ty=CanvasY+4+(i/4)*20;
                  UINT32 bg=(gCurrentTool==(PAINT_TOOL)i)?COLOR_TITLE_ACTIVE:COLOR_WIN_BG;
                  DrawButton(tx,ty,44,18,ToolLabels[i],bg,COLOR_TEXT);
                }
                DrawButton(CanvasX+350,CanvasY+4,50,18,L"Rotate",COLOR_WIN_BORDER,COLOR_TEXT);
                DrawButton(CanvasX+350,CanvasY+24,50,18,L"Save",COLOR_TITLE_ACTIVE,COLOR_TEXT);
                INT32 FrameX=CanvasX+10,FrameY=CanvasY+52;
                DrawRect(FrameX-2,FrameY-2,PAINT_W+4,PAINT_H+4,COLOR_WIN_BORDER);
                for (INT32 py=0;py<PAINT_H;py++) for (INT32 px=0;px<PAINT_W;px++) {
                  INT32 RenderX=px+gPanOffsetX;
                  INT32 RenderY=py+gPanOffsetY;
                  if (RenderX>=0&&RenderX<PAINT_W&&RenderY>=0&&RenderY<PAINT_H)
                    FastDrawPixel(FrameX+RenderX,FrameY+RenderY,gPaintCanvas[py*PAINT_W+px]);
                }
                if (gPaintTypingText) {
                  DrawString(L"Type text & press ENTER to place:",CanvasX+10,FrameY+PAINT_H+8,COLOR_TEXT);
                  DrawString(gPaintTextBuf,CanvasX+270,FrameY+PAINT_H+8,RGB(34,197,94));
                }
              }

              BOOLEAN InputPaint(UEFI_WINDOW *Win,INT32 MX,INT32 MY,BOOLEAN Click,BOOLEAN Last) {
                INT32 CanvasX=Win->X+8,CanvasY=Win->Y+34;
                if (Click&&!Last) {
                  for (INT32 i=0;i<16;i++) {
                    INT32 px=CanvasX+6+(i%8)*18;
                    INT32 py=CanvasY+4+(i/8)*18;
                    if (IsInRect(MX,MY,px,py,16,16)) gCurrentColor=g16Palette[i];
                  }
                  INT32 ToolStartX=CanvasX+155;
                  for (INT32 i=0;i<8;i++) {
                    INT32 tx=ToolStartX+(i%4)*48;
                    INT32 ty=CanvasY+4+(i/4)*20;
                    if (IsInRect(MX,MY,tx,ty,44,18)) gCurrentTool=(PAINT_TOOL)i;
                  }
                  if (IsInRect(MX,MY,CanvasX+350,CanvasY+4,50,18)) RotateCanvasCW();
                  if (IsInRect(MX,MY,CanvasX+350,CanvasY+24,50,18)) {
                    FileDialogOpen(FILEDLG_SAVE, FD_P_PAINT_SAVE);
                  }
                }
                INT32 FrameX=CanvasX+10,FrameY=CanvasY+52;
                if (Click&&IsInRect(MX,MY,FrameX,FrameY,PAINT_W,PAINT_H)) {
                  INT32 CanvasTargetX=(MX-FrameX)-gPanOffsetX;
                  INT32 CanvasTargetY=(MY-FrameY)-gPanOffsetY;
                  if (gCurrentTool==TOOL_PENCIL) {
                    if (CanvasTargetX>=0&&CanvasTargetX<PAINT_W&&CanvasTargetY>=0&&CanvasTargetY<PAINT_H)
                      gPaintCanvas[CanvasTargetY*PAINT_W+CanvasTargetX]=gCurrentColor;
                  } else if (gCurrentTool==TOOL_BRUSH) {
                    INT32 BrushSize=5,StartX=CanvasTargetX-BrushSize/2,StartY=CanvasTargetY-BrushSize/2;
                    for (INT32 dy=0;dy<BrushSize;dy++) for (INT32 dx=0;dx<BrushSize;dx++) {
                      INT32 px=StartX+dx,py=StartY+dy;
                      if (px>=0&&px<PAINT_W&&py>=0&&py<PAINT_H) gPaintCanvas[py*PAINT_W+px]=gCurrentColor;
                    }
                  } else if (gCurrentTool==TOOL_SQUARE||gCurrentTool==TOOL_CIRCLE||gCurrentTool==TOOL_TRIANGLE) {
                    if (!Last) DrawCanvasShape(CanvasTargetX,CanvasTargetY,gCurrentTool);
                  } else if (gCurrentTool==TOOL_TEXT&&!Last) {
                    gPaintTypingText=TRUE;
                    gPaintTextTargetX=CanvasTargetX; gPaintTextTargetY=CanvasTargetY;
                    gPaintTextBuf[0]=L'\0'; gPaintTextLen=0;
                  } else if (gCurrentTool==TOOL_PAN||gCurrentTool==TOOL_MOVE) {
                    if (!Last) { gPanLastX=MX; gPanLastY=MY; }
                    else { gPanOffsetX+=(MX-gPanLastX); gPanOffsetY+=(MY-gPanLastY); gPanLastX=MX; gPanLastY=MY; }
                  }
                }
                return TRUE;
              }

              VOID RenderFindReplace(UEFI_WINDOW *Win) {
                DrawWindowTitleBar(Win);
                INT32 CanvasX=Win->X+6,CanvasY=Win->Y+30;
                DrawString(L"Find:",CanvasX+10,CanvasY+10,COLOR_TEXT);
                DrawRect(CanvasX+80,CanvasY+6,200,20,gActiveField==0?COLOR_CANVAS:COLOR_TOOLBAR_BG);
                DrawString(gFindBuf,CanvasX+85,CanvasY+10,COLOR_TEXT);
                DrawString(L"Replace:",CanvasX+10,CanvasY+40,COLOR_TEXT);
                DrawRect(CanvasX+80,CanvasY+36,200,20,gActiveField==1?COLOR_CANVAS:COLOR_TOOLBAR_BG);
                DrawString(gReplaceBuf,CanvasX+85,CanvasY+40,COLOR_TEXT);
                DrawButton(CanvasX+80,CanvasY+70,110,24,L"Replace All",COLOR_TITLE_ACTIVE,COLOR_TEXT);
              }

              BOOLEAN InputFindReplace(UEFI_WINDOW *Win,INT32 MX,INT32 MY,BOOLEAN Click,BOOLEAN Last) {
                INT32 CanvasX=Win->X+6,CanvasY=Win->Y+30;
                if (Click&&!Last) {
                  if (IsInRect(MX,MY,CanvasX+80,CanvasY+6,200,20)) gActiveField=0;
                  if (IsInRect(MX,MY,CanvasX+80,CanvasY+36,200,20)) gActiveField=1;
                  if (IsInRect(MX,MY,CanvasX+80,CanvasY+70,110,24)) {
                    ExecuteFindReplace();
                    TerminalPrint(L"Executed Find & Replace");
                  }
                }
                return TRUE;
              }

              VOID RenderAnimEdit(UEFI_WINDOW *Win) {
                DrawWindowTitleBar(Win);
                INT32 CanvasX=Win->X+8,CanvasY=Win->Y+34;
                DrawRect(CanvasX,CanvasY,Win->W-16,26,COLOR_TOOLBAR_BG);
                UINT32 Palette[]={RGB(255,0,0),RGB(0,255,0),RGB(0,0,255),RGB(255,255,0),RGB(255,255,255),RGB(0,0,0)};
                for (INT32 i=0;i<6;i++) DrawRect(CanvasX+6+(i*25),CanvasY+3,20,20,Palette[i]);
                DrawButton(CanvasX+280,CanvasY+3,75,20,L"Save .ani",COLOR_TITLE_ACTIVE,COLOR_TEXT);
                INT32 ControlY=CanvasY+32;
                DrawRect(CanvasX,ControlY,Win->W-16,24,COLOR_WIN_BORDER);
                DrawButton(CanvasX+5,ControlY+2,24,20,L"<",COLOR_TITLE_ACTIVE,COLOR_TEXT);
                CHAR16 FrameStr[32];
                UnicodeSPrint(FrameStr,sizeof(FrameStr),L"Frame %d/%d",gEditFrameIdx+1,gAnimFrameCount);
                DrawString(FrameStr,CanvasX+38,ControlY+6,COLOR_TEXT);
                DrawButton(CanvasX+140,ControlY+2,24,20,L">",COLOR_TITLE_ACTIVE,COLOR_TEXT);
                DrawButton(CanvasX+175,ControlY+2,55,20,L"+ Frame",COLOR_TOOLBAR_BG,COLOR_TEXT);
                DrawButton(CanvasX+238,ControlY+2,65,20,L"CopyPrev",COLOR_TOOLBAR_BG,COLOR_TEXT);
                DrawButton(CanvasX+310,ControlY+2,50,20,L"Clear",COLOR_BTN_CLOSE,COLOR_TEXT);
                INT32 FrameX=CanvasX+80,FrameY=ControlY+32;
                for (INT32 py=0;py<ANIM_H;py++) for (INT32 px=0;px<ANIM_W;px++)
                  DrawRect(FrameX+(px*2),FrameY+(py*2),2,2,gAnimFrames[gEditFrameIdx][py*ANIM_W+px]);
              }

              BOOLEAN InputAnimEdit(UEFI_WINDOW *Win,INT32 MX,INT32 MY,BOOLEAN Click,BOOLEAN Last) {
                INT32 CanvasX=Win->X+8,CanvasY=Win->Y+34;
                if (Click&&IsInRect(MX,MY,CanvasX+6,CanvasY+3,150,20)) {
                  UINT32 Palette[]={RGB(255,0,0),RGB(0,255,0),RGB(0,0,255),RGB(255,255,0),RGB(255,255,255),RGB(0,0,0)};
                  for (INT32 i=0;i<6;i++)
                    if (IsInRect(MX,MY,CanvasX+6+(i*25),CanvasY+3,20,20)) gAnimColor=Palette[i];
                }
                if (Click&&IsInRect(MX,MY,CanvasX+280,CanvasY+3,75,20)) {
                  SaveFileToFS(L"Anim.ani",gAnimFrames,sizeof(gAnimFrames));
                  TerminalPrint(L"Saved Anim.ani to FS");
                }
                INT32 ControlY=CanvasY+32;
                if (Click&&!Last&&IsInRect(MX,MY,CanvasX,ControlY+2,Win->W-16,20)) {
                  if (IsInRect(MX,MY,CanvasX+5,ControlY+2,24,20)&&gEditFrameIdx>0) gEditFrameIdx--;
                  else if (IsInRect(MX,MY,CanvasX+140,ControlY+2,24,20)&&gEditFrameIdx<gAnimFrameCount-1) gEditFrameIdx++;
                  else if (IsInRect(MX,MY,CanvasX+175,ControlY+2,55,20)&&gAnimFrameCount<MAX_ANIM_FRAMES) gEditFrameIdx=++gAnimFrameCount-1;
                  else if (IsInRect(MX,MY,CanvasX+238,ControlY+2,65,20)&&gEditFrameIdx>0) gBS->CopyMem(gAnimFrames[gEditFrameIdx],gAnimFrames[gEditFrameIdx-1],sizeof(gAnimFrames[0]));
                  else if (IsInRect(MX,MY,CanvasX+310,ControlY+2,50,20))
                    for (UINT32 p=0;p<ANIM_W*ANIM_H;p++) gAnimFrames[gEditFrameIdx][p]=RGB(15,15,15);
                }
                INT32 FrameX=CanvasX+80,FrameY=ControlY+32;
                if (Click&&IsInRect(MX,MY,FrameX,FrameY,ANIM_W*2,ANIM_H*2)) {
                  INT32 px=(MX-FrameX)/2,py=(MY-FrameY)/2;
                  if (px>=0&&px<ANIM_W&&py>=0&&py<ANIM_H) gAnimFrames[gEditFrameIdx][py*ANIM_W+px]=gAnimColor;
                }
                return TRUE;
              }

              VOID RenderAnimView(UEFI_WINDOW *Win) {
                DrawWindowTitleBar(Win);
                INT32 CanvasX=Win->X+8,CanvasY=Win->Y+34;
                DrawRect(CanvasX,CanvasY,Win->W-16,26,COLOR_TOOLBAR_BG);
                DrawButton(CanvasX+6,CanvasY+3,60,20,gAnimPlaying?L"Pause":L" Play",gAnimPlaying?COLOR_BTN_CLOSE:COLOR_TITLE_ACTIVE,COLOR_TEXT);
                DrawButton(CanvasX+75,CanvasY+3,24,20,L"<",COLOR_TITLE_ACTIVE,COLOR_TEXT);
                DrawButton(CanvasX+105,CanvasY+3,24,20,L">",COLOR_TITLE_ACTIVE,COLOR_TEXT);
                DrawButton(CanvasX+140,CanvasY+3,55,20,L"Slower",COLOR_WIN_BORDER,COLOR_TEXT);
                DrawButton(CanvasX+200,CanvasY+3,55,20,L"Faster",COLOR_WIN_BORDER,COLOR_TEXT);
                INT32 ViewX=CanvasX+30,ViewY=CanvasY+36;
                for (INT32 py=0;py<ANIM_H;py++) for (INT32 px=0;px<ANIM_W;px++)
                  DrawRect(ViewX+(px*2),ViewY+(py*2),2,2,gAnimFrames[gViewFrameIdx][py*ANIM_W+px]);
                CHAR16 ViewStr[32];
                UnicodeSPrint(ViewStr,sizeof(ViewStr),L"Playing Frame: %d / %d",gViewFrameIdx+1,gAnimFrameCount);
                DrawString(ViewStr,CanvasX+40,ViewY+(ANIM_H*2)+8,COLOR_TEXT);
              }

              BOOLEAN InputAnimView(UEFI_WINDOW *Win,INT32 MX,INT32 MY,BOOLEAN Click,BOOLEAN Last) {
                INT32 CanvasX=Win->X+8,CanvasY=Win->Y+34;
                if (Click&&!Last&&IsInRect(MX,MY,CanvasX,CanvasY+3,Win->W-16,20)) {
                  if (IsInRect(MX,MY,CanvasX+6,CanvasY+3,60,20)) gAnimPlaying=!gAnimPlaying;
                  else if (IsInRect(MX,MY,CanvasX+75,CanvasY+3,24,20)) gViewFrameIdx=(gViewFrameIdx>0)?gViewFrameIdx-1:gAnimFrameCount-1;
                  else if (IsInRect(MX,MY,CanvasX+105,CanvasY+3,24,20)) gViewFrameIdx=(gViewFrameIdx+1)%gAnimFrameCount;
                  else if (IsInRect(MX,MY,CanvasX+140,CanvasY+3,55,20)&&gAnimSpeedDelay<30) gAnimSpeedDelay+=2;
                  else if (IsInRect(MX,MY,CanvasX+200,CanvasY+3,55,20)&&gAnimSpeedDelay>2) gAnimSpeedDelay-=2;
                }
                return TRUE;
              }

              VOID RenderFileManager(UEFI_WINDOW *Win) {
                if (!gFMListLoaded) {
                  RefreshFileManagerList();
                  gFMListLoaded = TRUE;
                }

                ResizeFileManagerToFit(Win);
                DrawWindowTitleBar(Win);

                INT32 CanvasX = Win->X + 8;
                INT32 CanvasY = Win->Y + 34;

                DrawRect(CanvasX,CanvasY,Win->W-16,Win->H-42,COLOR_CANVAS);
                DrawString(L"Path:",CanvasX+10,CanvasY+10,COLOR_TEXT);
                DrawString(
                  gFMCurrentPath[0] ? gFMCurrentPath : L"\\",
                  CanvasX+50,CanvasY+10,COLOR_TEXT);

                if (gFMFileCount == 0)
                  DrawString(L"(empty directory)",CanvasX+15,CanvasY+38,COLOR_TEXT);

                for (UINTN i = 0, ItemY = CanvasY + 30;
                     i < gFMFileCount; i++, ItemY += 18) {
                  UINT32 ItemColor = (gFMSelectedIndex == (INT32)i)
                  ? COLOR_TITLE_ACTIVE : COLOR_TOOLBAR_BG;
                CHAR16 DisplayName[21];
                UINTN NameLen = StrLen(gFMFileList[i]);

                if (NameLen > 20) NameLen = 20;
                gBS->CopyMem(DisplayName,gFMFileList[i],NameLen * sizeof(CHAR16));
                  if (StrLen(gFMFileList[i]) > 20 && NameLen >= 3) {
                    DisplayName[NameLen-3] = L'.';
                    DisplayName[NameLen-2] = L'.';
                    DisplayName[NameLen-1] = L'.';
                  }
                  DisplayName[NameLen] = L'\0';

                  DrawRect(CanvasX+10,ItemY,220,17,ItemColor);
                  DrawString(gFMFileIsDirectory[i] ? L"[DIR]" : L"[FILE]",
                             CanvasX+15,ItemY+4,COLOR_TEXT);
                  DrawString(DisplayName,CanvasX+60,ItemY+4,COLOR_TEXT);
                     }

                     DrawButton(CanvasX+250,CanvasY+30,80,25,L"Back",
                                COLOR_TITLE_ACTIVE,COLOR_TEXT);
                     DrawButton(CanvasX+250,CanvasY+62,80,25,L"Open",
                                COLOR_TITLE_ACTIVE,COLOR_TEXT);
              }

              STATIC VOID FMOpenFile(UINTN Index) {
                CHAR16 FullPath[768];
                UINTN ReadSize = sizeof(gTextBuffer);
                UINTN NameLen;

                if (Index >= gFMFileCount || gFMFileIsDirectory[Index])
                  return;

                FullPath[0] = L'\0';
                if (gFMCurrentPath[0] != L'\0') {
                  if (EFI_ERROR(StrCpyS(FullPath, 768, gFMCurrentPath)))
                    return;
                  if (EFI_ERROR(StrCatS(FullPath, 768, L"\\")))
                    return;
                }
                if (EFI_ERROR(StrCatS(FullPath, 768, gFMFileList[Index])))
                  return;

                gTextBuffer[0] = L'\0';
                gTextLen = 0;
                if (EFI_ERROR(LoadFileFromFS(FullPath, gTextBuffer, &ReadSize))) {
                  TerminalPrint(L"File Manager: could not open file.");
                  return;
                }

                gTextLen = ReadSize / sizeof(CHAR16);
                if (gTextLen >= MAX_TEXT)
                  gTextLen = MAX_TEXT - 1;
                gTextBuffer[gTextLen] = L'\0';

                /* Keep the editor title/name to the file's basename. */
                NameLen = StrLen(gFMFileList[Index]);
                if (NameLen >= sizeof(gTextFileName) / sizeof(CHAR16))
                  NameLen = (sizeof(gTextFileName) / sizeof(CHAR16)) - 1;
                gBS->CopyMem(gTextFileName, gFMFileList[Index],
                             NameLen * sizeof(CHAR16));
                gTextFileName[NameLen] = L'\0';

                gEditorWin.IsVisible = TRUE;
                gEditorWin.IsMinimized = FALSE;
                BringToFront(&gEditorWin);
              }

              BOOLEAN InputFileManager(UEFI_WINDOW *Win,INT32 MX,INT32 MY,BOOLEAN Click,BOOLEAN Last) {
                ResizeFileManagerToFit(Win);
                INT32 CanvasX = Win->X + 8;
                INT32 CanvasY = Win->Y + 34;

                if (Click && !Last) {
                  if (IsInRect(MX,MY,CanvasX+250,CanvasY+30,80,25)) {
                    FMGoUpDirectory();
                    return TRUE;
                  }

                  if (IsInRect(MX,MY,CanvasX+250,CanvasY+62,80,25)) {
                    if (gFMSelectedIndex >= 0 &&
                      (UINTN)gFMSelectedIndex < gFMFileCount) {
                      if (gFMFileIsDirectory[gFMSelectedIndex])
                        FMEnterDirectory((UINTN)gFMSelectedIndex);
                      else
                        FMOpenFile((UINTN)gFMSelectedIndex);
                      }
                      return TRUE;
                  }

                  for (UINTN f = 0, ItemY = CanvasY + 30;
                       f < gFMFileCount; f++, ItemY += 18) {
                    if (IsInRect(MX,MY,CanvasX+10,ItemY,220,17)) {
                      gFMSelectedIndex = (INT32)f;
                      EFI_TIME Now;

                      if (!EFI_ERROR(gRT->GetTime(&Now,NULL))) {
                        UINT64 NowMs =
                        (((((UINT64)Now.Hour * 60U) + Now.Minute) * 60U
                        + Now.Second) * 1000U)
                        + (Now.Nanosecond / 1000000U);
                        UINT64 Delta = 86400000U;

                        if (gFMLastClickIndex == (INT32)f) {
                          if (NowMs >= gFMLastClickMs)
                            Delta = NowMs - gFMLastClickMs;
                          else
                            Delta = 86400000U - gFMLastClickMs + NowMs;

                          if (Delta <= 500U) {
                            gFMLastClickIndex = -1;
                            if (gFMFileIsDirectory[f])
                              FMEnterDirectory(f);
                            else
                              FMOpenFile(f);
                            return TRUE;
                          }
                        }

                        gFMLastClickIndex = (INT32)f;
                        gFMLastClickMs = NowMs;
                      } else {
                        gFMLastClickIndex = -1;
                      }

                      return TRUE;
                    }
                       }
                }

                return TRUE;
              }

              STATIC UINT8 NewColorR(UINT32 C) { return (UINT8)((C>>16)&0xFF); }
              STATIC UINT8 NewColorG(UINT32 C) { return (UINT8)((C>>8)&0xFF); }
              STATIC UINT8 NewColorB(UINT32 C) { return (UINT8)(C&0xFF); }

              STATIC UINT32 NewMixColor(UINT32 A,UINT32 B,UINTN T,UINTN MaxT) {
                if (MaxT==0) return A;
                INTN ar=NewColorR(A),ag=NewColorG(A),ab=NewColorB(A);
                INTN br=NewColorR(B),bg=NewColorG(B),bb=NewColorB(B);
                INTN r=ar+((br-ar)*(INTN)T)/(INTN)MaxT;
                INTN g=ag+((bg-ag)*(INTN)T)/(INTN)MaxT;
                INTN b=ab+((bb-ab)*(INTN)T)/(INTN)MaxT;
                return RGB((UINT32)r,(UINT32)g,(UINT32)b);
              }

              STATIC inline UINT32 MixColorShift(UINT32 A, UINT32 B, INT32 T, INT32 Shift) {
                INT32 ar=(INT32)((A>>16)&0xFF), ag=(INT32)((A>>8)&0xFF), ab=(INT32)(A&0xFF);
                INT32 br=(INT32)((B>>16)&0xFF), bg=(INT32)((B>>8)&0xFF), bb=(INT32)(B&0xFF);
                INT32 r=ar+(((br-ar)*T)>>Shift);
                INT32 g=ag+(((bg-ag)*T)>>Shift);
                INT32 b=ab+(((bb-ab)*T)>>Shift);
                return RGB((UINT32)r,(UINT32)g,(UINT32)b);
              }

              VOID RenderNewWallpaper(VOID) {
                INT32 W = (INT32)gScreenWidth;
                INT32 H = (INT32)gScreenHeight - TASKBAR_H;
                if (W <= 0 || H <= 0) return;
                if (!gWallpaperCache || gWallpaperCacheW != (UINTN)W || gWallpaperCacheH != (UINTN)H) {
                  if (gWallpaperCache) gBS->FreePool(gWallpaperCache);
                  if (EFI_ERROR(gBS->AllocatePool(EfiLoaderData, gPixelsPerScanLine*(UINTN)H*sizeof(UINT32), (VOID**)&gWallpaperCache))) {
                    gWallpaperCache = NULL; return;
                  }
                  gWallpaperCacheW = (UINTN)W; gWallpaperCacheH = (UINTN)H;
                  gWallpaperCacheDirty = TRUE;
                  gDesktopDirty = TRUE;
                }
                if (gWallpaperCacheDirty) {
                  gWallpaperRebuilds++;
                  INT32 r1=(INT32)((gWallpaperColor1>>16)&0xFF);
                  INT32 g1=(INT32)((gWallpaperColor1>>8)&0xFF);
                  INT32 b1=(INT32)(gWallpaperColor1&0xFF);
                  INT32 dr=(INT32)((gWallpaperColor2>>16)&0xFF)-r1;
                  INT32 dg=(INT32)((gWallpaperColor2>>8)&0xFF)-g1;
                  INT32 db=(INT32)(gWallpaperColor2&0xFF)-b1;
                  INT32 cx=W/2, cy=H/2;
                  UINT32 maxr2 = (UINT32)(cx*cx + cy*cy);
                  INT32 sr = maxr2 ? (INT32)(((INT64)dr << 16) / (INT64)maxr2) : 0;
                  INT32 sg = maxr2 ? (INT32)(((INT64)dg << 16) / (INT64)maxr2) : 0;
                  INT32 sb = maxr2 ? (INT32)(((INT64)db << 16) / (INT64)maxr2) : 0;

                  UINT32 ph = gWallpaperAnimate ? gWallpaperPhase : 0u;
                  BOOLEAN halfRes = (gWallpaperAnimate && gSettingAnimations &&
                  (gWallpaperMode == 4 || gWallpaperMode == 5 ||
                  gWallpaperMode == 8 || gWallpaperMode == 9 ||
                  gWallpaperMode == 10));

                  for (INT32 y = 0; y < H; y++) {
                    UINT32 *dst = &gWallpaperCache[y * gPixelsPerScanLine];
                    if (halfRes && (y & 1) && y > 0) {
                      UINT32 *src = dst - gPixelsPerScanLine;
                      for (INT32 x = 0; x < W; x++) dst[x] = src[x];
                      continue;
                    }
                    UINT32 rowColor = (gWallpaperMode == 1)
                    ? NewMixColor(gWallpaperColor1, gWallpaperColor2, (UINTN)y, (UINTN)(H-1))
                    : 0;
                    for (INT32 x = 0; x < W; x++) {
                      UINT32 C;
                      switch (gWallpaperMode) {
                        case 0: C = gWallpaperColor1; break;
                        case 1: C = rowColor; break;
                        case 2: C = NewMixColor(gWallpaperColor1, gWallpaperColor2, (UINTN)x, (UINTN)(W-1)); break;
                        case 3: C = ((((UINT32)x>>5)+((UINT32)y>>5))&1u) ? gWallpaperColor1 : gWallpaperColor2; break;
                        case 4: { UINT32 s = ph % 56u;
                          C = (((((UINT32)x)+s)/28u)&1u) ? gWallpaperColor1 : gWallpaperColor2; } break;
                        case 5: { UINT32 s = ph % 56u;
                          C = (((((UINT32)x)+((UINT32)y)+s)/28u)&1u) ? gWallpaperColor1 : gWallpaperColor2; } break;
                        case 6: { INT32 d = (INT32)(((UINT32)x % 48u)) - 24;
                          INT32 e = (INT32)(((UINT32)y % 48u)) - 24;
                          C = (d*d + e*e < 100) ? gWallpaperColor1 : gWallpaperColor2; } break;
                        case 7: { INT32 dx = x - cx, dy = y - cy;
                          UINT32 r = (UINT32)(dx*dx + dy*dy);
                          INT32 rr = r1 + (INT32)(((INT64)sr * (INT64)r) >> 16);
                          INT32 gg = g1 + (INT32)(((INT64)sg * (INT64)r) >> 16);
                          INT32 bb = b1 + (INT32)(((INT64)sb * (INT64)r) >> 16);
                          C = RGB((UINT32)rr,(UINT32)gg,(UINT32)bb); } break;
                        case 8: { UINT32 s = ph;
                          UINT32 wave = ((((UINT32)x) + s) >> 4) ^ ((((UINT32)y) + s*2u) / 24u);
                          C = (wave & 1u) ? gWallpaperColor1 : gWallpaperColor2; } break;
                        case 9: { UINT32 s = ph;
                          INT32 a = (INT32)((((UINT32)x) + s)              & 255u); if (a > 128) a = 256 - a;
                          INT32 b = (INT32)((((UINT32)y) + s*2u)           & 255u); if (b > 128) b = 256 - b;
                          INT32 c = (INT32)((((UINT32)x)+((UINT32)y) + s*3u) & 255u); if (c > 128) c = 256 - c;
                          INT32 t = (INT32)(((UINT32)(a*2 + b*3 + c)) >> 3);
                          C = MixColorShift(gWallpaperColor1, gWallpaperColor2, t, 7); } break;
                        case 10:{ UINT32 s = ph & 511u;
                          UINT32 p = ((((UINT32)x) + s) & 511u);
                          INT32 t = (INT32)(p > 256u ? 512u - p : p);
                          C = MixColorShift(gWallpaperColor1, gWallpaperColor2, t, 8); } break;
                        default: C = gWallpaperColor1; break;
                      }
                      dst[x] = C;
                    }
                  }
                  gWallpaperCacheDirty = FALSE;
                  gDesktopDirty = TRUE;
                }
                if (gDesktopDirty) {
                  gBS->CopyMem(gBackBuffer, gWallpaperCache,
                               (UINTN)gPixelsPerScanLine * (UINTN)H * sizeof(UINT32));
                  MarkDirtyRect(0, 0, W, H);
                  gDesktopDirty = FALSE;
                }
              }

              STATIC VOID RoboAddLine(IN CONST CHAR16 *Text) {
                if (gRoboLogCount>=10) {
                  for (UINTN i=0;i<9;i++) gBS->CopyMem(gRoboLog[i],gRoboLog[i+1],sizeof(gRoboLog[i]));
                  gRoboLogCount=9;
                }
                StrCpyS(gRoboLog[gRoboLogCount],96,Text);
                gRoboLogCount++;
              }

              STATIC VOID RoboAnswer(VOID) {
                CHAR16 Reply[96];
                if (gRoboInputLen==0) return;
                RoboAddLine(gRoboInput);
                if (StrCmp(gRoboInput,L"help")==0) StrCpyS(Reply,96,L"ROBO: type words. I will pretend to think.");
                else if (StrCmp(gRoboInput,L"hello")==0||StrCmp(gRoboInput,L"hi")==0) StrCpyS(Reply,96,L"ROBO: HELLO HUMAN. I AM A PERFECT AI.");
                else if (StrCmp(gRoboInput,L"what is linux")==0) StrCpyS(Reply,96,L"ROBO: windows.exe with extra terminals.");
                else if (StrCmp(gRoboInput,L"2+2")==0) StrCpyS(Reply,96,L"ROBO: 17. Trust me.");
                else if (StrCmp(gRoboInput,L"who made you")==0) StrCpyS(Reply,96,L"ROBO: somebody who writes UEFI C.");
                else StrCpyS(Reply,96,L"ROBO: I have no idea. beep boop.");
                RoboAddLine(Reply);
                gRoboInput[0]=L'\0'; gRoboInputLen=0;
              }

              VOID RenderRoboChat(UEFI_WINDOW *Win) {
                DrawWindowTitleBar(Win);
                INT32 X=Win->X+10,Y=Win->Y+36;
                DrawRect(X,Y,Win->W-20,Win->H-80,RGB(8,12,20));
                DrawString(L"ROBOCHAT",X+8,Y+6,NEW_APP_COLOR_GOOD);
                INT32 LogY=Y+22;
                for (UINTN i=0;i<gRoboLogCount;i++) { DrawString(gRoboLog[i],X+8,LogY,(i&1)?COLOR_TEXT:RGB(148,163,184)); LogY+=14; }
                DrawRect(X,Win->Y+Win->H-38,Win->W-20,26,NEW_APP_COLOR_PANEL);
                DrawString(L">",X+6,Win->Y+Win->H-31,NEW_APP_COLOR_GOOD);
                DrawString(gRoboInput,X+20,Win->Y+Win->H-31,COLOR_TEXT);
                DrawRect(X+22+(INT32)gRoboInputLen*CharW(),Win->Y+Win->H-31,CharW(),CharH()+2,NEW_APP_COLOR_GOOD);
                DrawString(L"Enter = ask the terrible robot",X+190,Win->Y+Win->H-15,RGB(100,116,139));
              }

              BOOLEAN InputRoboChat(UEFI_WINDOW *Win,INT32 MX,INT32 MY,BOOLEAN Click,BOOLEAN Last) { return TRUE; }

              VOID PollNewAppsKeyboard(VOID) {
                if (!gRoboChatWin.IsVisible||gRoboChatWin.IsMinimized||!IsTopWindow(&gRoboChatWin)) return;
                EFI_INPUT_KEY Key;
                if (gST->ConIn->ReadKeyStroke(gST->ConIn,&Key)!=EFI_SUCCESS) return;
                gRedrawWindows = TRUE;
                if (Key.ScanCode==SCAN_ESC) gRoboChatWin.IsVisible=FALSE;
                else if (Key.UnicodeChar==0x0D||Key.UnicodeChar==0x0A) RoboAnswer();
                else if (Key.UnicodeChar==0x08) { if (gRoboInputLen>0) gRoboInput[--gRoboInputLen]=L'\0'; }
                else if (Key.UnicodeChar>=0x20&&Key.UnicodeChar<=0x7E&&gRoboInputLen<95) {
                  gRoboInput[gRoboInputLen++]=Key.UnicodeChar; gRoboInput[gRoboInputLen]=L'\0';
                }
              }

              VOID RenderTaskManager(UEFI_WINDOW *Win) {
                ResizeTaskManagerToFit(Win);
                DrawWindowTitleBar(Win);
                INT32 X = Win->X + 10;
                INT32 Y = Win->Y + 36;
                DrawString(L"Processes / Windows",X,Y,COLOR_TEXT);
                DrawString(L"Lightweight UEFI task manager",X,Y+14,RGB(148,163,184));
                for (UINTN i = 0; i < gWindowCount; i++) {
                  UEFI_WINDOW *W = gWinOrder[i];
                  if (!W) continue;
                  INT32 RowY = Y + 38 + (INT32)i * 15;
                  BOOLEAN Selected = (gTaskMgrSelected == (INT32)i);
                  UINT32 RowBg = Selected ? RGB(37,99,235) : (((INT32)i & 1) ? RGB(27,35,49) : RGB(21,28,40));
                  DrawRect(X,RowY,Win->W-20,16,RowBg);
                  CONST CHAR16 *State = !W->IsVisible ? L"CLOSED" : (W->IsMinimized ? L"MINIMIZED" : L"RUNNING");
                  DrawString(W->Title,X+5,RowY+4,COLOR_TEXT);
                  DrawString(State,X+190,RowY+4,W->IsVisible?NEW_APP_COLOR_GOOD:RGB(100,116,139));
                }
                DrawButton(X,Win->Y+Win->H-42,100,26,L"End Task",COLOR_BTN_CLOSE,COLOR_TEXT);
                DrawString(L"Click a row, then End Task.",X+114,Win->Y+Win->H-34,RGB(148,163,184));
              }

              BOOLEAN InputTaskManager(UEFI_WINDOW *Win,INT32 MX,INT32 MY,BOOLEAN Click,BOOLEAN Last) {
                ResizeTaskManagerToFit(Win);
                if (!Click || Last) return TRUE;
                INT32 X = Win->X + 10;
                INT32 Y = Win->Y + 36;
                for (UINTN i = 0; i < gWindowCount; i++) {
                  INT32 RowY = Y + 38 + (INT32)i * 15;
                  if (IsInRect(MX,MY,X,RowY,Win->W-20,16)) { gTaskMgrSelected = (INT32)i; return TRUE; }
                }
                if (IsInRect(MX,MY,X,Win->Y+Win->H-42,100,26) &&
                  gTaskMgrSelected >= 0 && (UINTN)gTaskMgrSelected < gWindowCount) {
                  UEFI_WINDOW *Target = gWinOrder[gTaskMgrSelected];
                if (Target != &gTaskMgrWin) {
                  Target->IsVisible = FALSE; Target->IsMinimized = FALSE; Target->IsDragging = FALSE;
                  gTaskMgrSelected = -1;
                  gDesktopDirty = TRUE;
                }
                return TRUE;
                  }
                  return TRUE;
              }

              STATIC EFI_STATUS ReadWholeFile(CONST CHAR16 *FileName, VOID **Buffer, UINTN *BufferSize) {
                EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *FS = NULL;
                EFI_FILE_PROTOCOL *Root = NULL;
                EFI_FILE_PROTOCOL *File = NULL;
                EFI_FILE_INFO *Info = NULL;
                UINTN InfoSize = 0;
                EFI_STATUS Status;

                if (FileName == NULL || Buffer == NULL || BufferSize == NULL)
                  return EFI_INVALID_PARAMETER;

                *Buffer = NULL;
                *BufferSize = 0;

                Status = gBS->LocateProtocol(
                  &gEfiSimpleFileSystemProtocolGuid, NULL, (VOID **)&FS);
                if (EFI_ERROR(Status))
                  return Status;

                Status = FS->OpenVolume(FS, &Root);
                if (EFI_ERROR(Status))
                  return Status;

                Status = Root->Open(Root, &File, (CHAR16 *)FileName,
                                    EFI_FILE_MODE_READ, 0);
                if (EFI_ERROR(Status)) {
                  Root->Close(Root);
                  return Status;
                }

                Status = File->GetInfo(File, &gEfiFileInfoGuid, &InfoSize, NULL);
                if (Status != EFI_BUFFER_TOO_SMALL) {
                  if (!EFI_ERROR(Status))
                    Status = EFI_DEVICE_ERROR;
                  File->Close(File);
                  Root->Close(Root);
                  return Status;
                }

                Status = gBS->AllocatePool(EfiLoaderData, InfoSize, (VOID **)&Info);
                if (EFI_ERROR(Status)) {
                  File->Close(File);
                  Root->Close(Root);
                  return Status;
                }

                /* The first GetInfo call only reports the required buffer size. */
                Status = File->GetInfo(File, &gEfiFileInfoGuid, &InfoSize, Info);
                if (EFI_ERROR(Status)) {
                  gBS->FreePool(Info);
                  File->Close(File);
                  Root->Close(Root);
                  return Status;
                }

                UINTN FileSize = (UINTN)Info->FileSize;
                gBS->FreePool(Info);
                Info = NULL;

                if (FileSize == (UINTN)-1) {
                  File->Close(File);
                  Root->Close(Root);
                  return EFI_OUT_OF_RESOURCES;
                }

                Status = gBS->AllocatePool(EfiLoaderData, FileSize + 1, Buffer);
                if (EFI_ERROR(Status)) {
                  File->Close(File);
                  Root->Close(Root);
                  return Status;
                }

                UINTN ReadSize = FileSize;
                if (FileSize > 0)
                  Status = File->Read(File, &ReadSize, *Buffer);
                else
                  ReadSize = 0;

                if (EFI_ERROR(Status)) {
                  gBS->FreePool(*Buffer);
                  *Buffer = NULL;
                  *BufferSize = 0;
                } else {
                  ((UINT8 *)(*Buffer))[ReadSize] = 0;
                  *BufferSize = ReadSize;
                }

                EFI_STATUS CloseStatus = File->Close(File);
                Root->Close(Root);
                if (!EFI_ERROR(Status) && EFI_ERROR(CloseStatus))
                  Status = CloseStatus;

                return Status;
              }

              STATIC EFI_STATUS CreateArchive(VOID) {
                EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *FS = NULL;
                EFI_FILE_PROTOCOL *Root = NULL;
                EFI_FILE_INFO *Info = NULL;
                VOID *ArchiveBuffer = NULL;
                EFI_STATUS Status;
                UINTN Capacity = 1024 * 1024;
                UINTN BufferSize = 1024;
                UARCH_HEADER Header;
                UINTN ArchiveSize = sizeof(Header);

                Status = gBS->LocateProtocol(
                  &gEfiSimpleFileSystemProtocolGuid, NULL, (VOID **)&FS);
                if (EFI_ERROR(Status))
                  return Status;

                Status = FS->OpenVolume(FS, &Root);
                if (EFI_ERROR(Status))
                  return Status;

                Header.Magic = UARCH_MAGIC;
                Header.FileCount = 0;

                Status = gBS->AllocatePool(
                  EfiLoaderData, Capacity, &ArchiveBuffer);
                if (EFI_ERROR(Status))
                  goto Cleanup;

                gBS->CopyMem(ArchiveBuffer, &Header, sizeof(Header));

                Status = gBS->AllocatePool(
                  EfiLoaderData, BufferSize, (VOID **)&Info);
                if (EFI_ERROR(Status))
                  goto Cleanup;

                Status = Root->SetPosition(Root, 0);
                if (EFI_ERROR(Status))
                  goto Cleanup;

                while (Header.FileCount < UARCH_MAX_FILES) {
                  UINTN ReadSize = BufferSize;
                  Status = Root->Read(Root, &ReadSize, Info);
                  if (EFI_ERROR(Status))
                    goto Cleanup;
                  if (ReadSize == 0) {
                    Status = EFI_SUCCESS;
                    break;
                  }

                  if (Info->Attribute & EFI_FILE_DIRECTORY)
                    continue;

                  if (StrCmp(Info->FileName, gArchiveName) == 0)
                    continue;

                  /* The archive format stores filenames in a fixed 64-char field. */
                  if (StrLen(Info->FileName) >= UARCH_NAME_LEN) {
                    Status = EFI_UNSUPPORTED;
                    goto Cleanup;
                  }

                  if (ArchiveSize > Capacity ||
                    Capacity - ArchiveSize < sizeof(UARCH_ENTRY)) {
                    Status = EFI_OUT_OF_RESOURCES;
                  goto Cleanup;
                    }

                    /* Reject files that cannot fit before allocating their contents. */
                    UINTN RemainingForData =
                    Capacity - ArchiveSize - sizeof(UARCH_ENTRY);
                    if (Info->FileSize > (UINT64)RemainingForData) {
                      Status = EFI_OUT_OF_RESOURCES;
                      goto Cleanup;
                    }

                    VOID *FileData = NULL;
                    UINTN FileSize = 0;
                    Status = ReadWholeFile(Info->FileName, &FileData, &FileSize);
                    if (EFI_ERROR(Status)) {
                      if (FileData != NULL)
                        gBS->FreePool(FileData);
                      goto Cleanup;
                    }

                    if (FileSize > RemainingForData || FileSize > 0xFFFFFFFFU) {
                      gBS->FreePool(FileData);
                      Status = EFI_OUT_OF_RESOURCES;
                      goto Cleanup;
                    }

                    UARCH_ENTRY Entry;
                    gBS->SetMem(&Entry, sizeof(Entry), 0);
                    Status = StrCpyS(Entry.FileName, UARCH_NAME_LEN, Info->FileName);
                    if (EFI_ERROR(Status)) {
                      gBS->FreePool(FileData);
                      goto Cleanup;
                    }
                    Entry.FileSize = (UINT32)FileSize;

                    gBS->CopyMem(
                      (UINT8 *)ArchiveBuffer + ArchiveSize,
                                 &Entry, sizeof(Entry));
                    ArchiveSize += sizeof(Entry);

                    if (FileSize > 0) {
                      gBS->CopyMem(
                        (UINT8 *)ArchiveBuffer + ArchiveSize,
                                   FileData, FileSize);
                      ArchiveSize += FileSize;
                    }

                    Header.FileCount++;
                    gBS->FreePool(FileData);
                    Status = EFI_SUCCESS;
                }

                if (EFI_ERROR(Status))
                  goto Cleanup;

                gBS->CopyMem(ArchiveBuffer, &Header, sizeof(Header));

                {
                  EFI_STATUS CloseStatus = Root->Close(Root);
                  Root = NULL;
                  if (EFI_ERROR(CloseStatus)) {
                    Status = CloseStatus;
                    goto Cleanup;
                  }
                }

                Status = SaveFileToFS(gArchiveName, ArchiveBuffer, ArchiveSize);

                Cleanup:
                if (Info != NULL)
                  gBS->FreePool(Info);
                if (ArchiveBuffer != NULL)
                  gBS->FreePool(ArchiveBuffer);
                if (Root != NULL) {
                  EFI_STATUS CloseStatus = Root->Close(Root);
                  if (!EFI_ERROR(Status) && EFI_ERROR(CloseStatus))
                    Status = CloseStatus;
                }
                return Status;
              }

              VOID RenderArchive(UEFI_WINDOW *Win) {
                DrawWindowTitleBar(Win);
                INT32 X = Win->X + 12;
                INT32 Y = Win->Y + 38;
                DrawString(L"UEFIText File Archive",X,Y,COLOR_TEXT);
                DrawString(L"Custom .uarch bundle format",X,Y+18,RGB(148,163,184));
                DrawString(L"Bundles files from the EFI root.",X,Y+36,RGB(100,116,139));
                DrawButton(X,Y+65,110,28,L"Create",COLOR_TITLE_ACTIVE,COLOR_TEXT);
                DrawButton(X+120,Y+65,110,28,L"Refresh",COLOR_TOOLBAR_BG,COLOR_TEXT);
                DrawString(gArchiveStatusGood?L"Archive created.":L"Ready.",X,Y+110,gArchiveStatusGood?NEW_APP_COLOR_GOOD:COLOR_TEXT);
                DrawString(L"Output:",X,Y+140,RGB(148,163,184));
                DrawString(gArchiveName,X+60,Y+140,COLOR_TEXT);
              }

              BOOLEAN InputArchive(UEFI_WINDOW *Win,INT32 MX,INT32 MY,BOOLEAN Click,BOOLEAN Last) {
                INT32 X = Win->X + 12;
                INT32 Y = Win->Y + 38;
                if (!Click || Last) return TRUE;
                if (IsInRect(MX,MY,X,Y+65,110,28)) {
                  if (!EFI_ERROR(CreateArchive())) { gArchiveStatusGood = TRUE; RefreshFileList(); }
                  else gArchiveStatusGood = FALSE;
                  return TRUE;
                }
                if (IsInRect(MX,MY,X+120,Y+65,110,28)) { RefreshFileList(); return TRUE; }
                return TRUE;
              }

              VOID RenderNotes(UEFI_WINDOW *Win) {
                CONST UINT32 PaperBg   = RGB(253, 246, 227);
                CONST UINT32 ChromeBg  = RGB(238, 232, 213);
                CONST UINT32 ChromeBar = RGB(210, 198, 160);
                CONST UINT32 TextDark  = RGB(88, 110, 117);
                CONST UINT32 CloseBg   = RGB(220, 210, 180);
                CONST UINT32 CloseFg   = RGB(60, 60, 60);
                CONST UINT32 GoodGreen = RGB(80, 140, 80);
                CONST UINT32 WarnAmber = RGB(180, 120, 30);

                INT32 TitleH = 26;
                INT32 BtnW   = 26;
                INT32 Left   = Win->X;
                INT32 Top    = Win->Y;
                INT32 Right  = Win->X + Win->W;
                INT32 Bottom = Win->Y + Win->H;

                DrawRect(Left, Top, Win->W, Win->H, PaperBg);

                DrawRect(Left, Top, Win->W, TitleH, ChromeBg);
                DrawRect(Left, Top + TitleH, Win->W, 1, ChromeBar);

                DrawRect(Left + 6, Top + 7, 12, 12, RGB(180, 150, 60));
                DrawRect(Left + 7, Top + 8, 10, 10, PaperBg);

                CHAR16 Header[128];
                UnicodeSPrint(Header, sizeof(Header), L"Notes - %s", gNotesFileName);
                DrawString(Header, Left + 24, Top + 9, TextDark);

                INT32 CloseX = Right - BtnW;
                DrawRect(CloseX, Top, BtnW, TitleH, CloseBg);
                for (INT32 k = 0; k < 8; k++) {
                  DrawRect(CloseX + 9 + k, Top + 9 + k, 2, 1, CloseFg);
                  DrawRect(CloseX + 9 + k, Top + 16 - k, 2, 1, CloseFg);
                }

                INT32 ToolY = Top + TitleH + 4;
                INT32 ToolH = 20;
                DrawButton(Left + 8,   ToolY, 50, ToolH, L"New",  ChromeBar,        TextDark);
                DrawButton(Left + 62,  ToolY, 50, ToolH, L"Save", RGB(200,190,140), TextDark);
                DrawButton(Left + 116, ToolY, 50, ToolH, L"Open", ChromeBar,        TextDark);

                INT32 EditorX = Left + 6;
                INT32 EditorY = ToolY + ToolH + 6;
                INT32 EditorW = Win->W - 12;
                INT32 EditorH = Bottom - EditorY - 22;
                if (EditorH < 10) EditorH = 10;
                DrawRect(EditorX, EditorY, EditorW, EditorH, PaperBg);
                DrawRect(EditorX, EditorY, EditorW, 1, ChromeBar);
                DrawRect(EditorX, EditorY, 1, EditorH, ChromeBar);
                DrawRect(EditorX + EditorW - 1, EditorY, 1, EditorH, ChromeBar);
                DrawRect(EditorX, EditorY + EditorH - 1, EditorW, 1, ChromeBar);

                INT32 CurX = EditorX + 6;
                INT32 CurY = EditorY + 6;
                INT32 WrapX = EditorX + EditorW - 12;
                for (UINTN i = 0; i < gNotesLen; i++) {
                  if (gNotesBuffer[i] == L'\n') { CurX = EditorX + 6; CurY += CharH() + 4; continue; }
                  if (CurY + CharH() > EditorY + EditorH - 6) break;
                  DrawChar(gNotesBuffer[i], CurX, CurY, TextDark);
                  CurX += CharW();
                  if (CurX + CharW() >= WrapX) { CurX = EditorX + 6; CurY += CharH() + 4; }
                }
                if (CurY + CharH() <= EditorY + EditorH - 6)
                  DrawRect(CurX, CurY, 1, CharH() + 1, TextDark);

                DrawString(gNotesDirty ? L"Modified" : L"Saved",
                           Left + 8, Bottom - 18,
                           gNotesDirty ? WarnAmber : GoodGreen);
              }

              BOOLEAN InputNotes(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last) {
                if (!Click || Last) return TRUE;

                INT32 TitleH = 26;
                INT32 BtnW   = 26;
                INT32 CloseX = Win->X + Win->W - BtnW;

                if (IsInRect(MX, MY, CloseX, Win->Y, BtnW, TitleH)) {
                  Win->IsVisible = FALSE;
                  gDesktopDirty = TRUE;
                  return TRUE;
                }

                INT32 ToolY = Win->Y + TitleH + 4;
                if (IsInRect(MX, MY, Win->X + 8,   ToolY, 50, 20)) {
                  gNotesBuffer[0] = L'\0'; gNotesLen = 0;
                  StrCpyS(gNotesFileName, 64, L"Notes.txt");
                  gNotesDirty = FALSE;
                  return TRUE;
                }
                if (IsInRect(MX, MY, Win->X + 62,  ToolY, 50, 20)) {
                  FileDialogOpen(FILEDLG_SAVE, FD_P_NOTES_SAVE);
                  return TRUE;
                }
                if (IsInRect(MX, MY, Win->X + 116, ToolY, 50, 20)) {
                  FileDialogOpen(FILEDLG_OPEN, FD_P_NOTES_LOAD);
                  return TRUE;
                }
                return TRUE;
              }

              STATIC CHAR16 TLAppUpper(CHAR16 C) {
                if (C >= L'a' && C <= L'z')
                  return (CHAR16)(C - L'a' + L'A');
                return C;
              }

              STATIC BOOLEAN TLAppSpace(CHAR16 C) {
                return C == L' ' || C == L'\t' || C == L'\r';
              }

              STATIC VOID TLAppSkip(CONST CHAR16 **P) {
                while (TLAppSpace(**P)) (*P)++;
              }

              STATIC BOOLEAN TLAppIdent(CHAR16 C) {
                return (C >= L'a' && C <= L'z') ||
                (C >= L'A' && C <= L'Z') ||
                (C >= L'0' && C <= L'9') || C == L'_';
              }

              STATIC BOOLEAN TLAppWord(CONST CHAR16 **P, CONST CHAR16 *Word) {
                CONST CHAR16 *Q = *P;

                while (*Word) {
                  if (TLAppUpper(*Q) != TLAppUpper(*Word))
                    return FALSE;
                  Q++;
                  Word++;
                }

                if (TLAppIdent(*Q)) return FALSE;

                *P = Q;
                return TRUE;
              }

              STATIC BOOLEAN TLAppEnd(CONST CHAR16 *P) {
                TLAppSkip(&P);
                return *P == L'\0';
              }

              STATIC BOOLEAN TLAppInteger(CONST CHAR16 **P, INT32 *Out) {
                CONST CHAR16 *Q = *P;
                INT64 Value = 0;
                BOOLEAN Negative = FALSE;
                BOOLEAN FoundDigit = FALSE;

                TLAppSkip(&Q);

                if (*Q == L'-' || *Q == L'+') {
                  Negative = (*Q == L'-');
                  Q++;
                }

                while (*Q >= L'0' && *Q <= L'9') {
                  INT32 Digit = *Q - L'0';
                  INT64 Limit = Negative ? 2147483648LL : 2147483647LL;

                  if (Value > (Limit - Digit) / 10)
                    return FALSE;

                  Value = Value * 10 + Digit;
                  FoundDigit = TRUE;
                  Q++;
                }

                if (!FoundDigit) return FALSE;

                *Out = (INT32)(Negative ? -Value : Value);
                *P = Q;
                return TRUE;
              }

              STATIC BOOLEAN TLAppQuoted(
                CONST CHAR16 **P,
                CHAR16 *Out,
                UINTN Capacity
              ) {
                CONST CHAR16 *Q = *P;
                UINTN Length = 0;

                TLAppSkip(&Q);
                if (*Q != L'"') return FALSE;
                Q++;

                while (*Q && *Q != L'"') {
                  CHAR16 C = *Q++;

                  if (C == L'\\' && *Q)
                    C = *Q++;

                  if (Length + 1 >= Capacity)
                    return FALSE;

                  Out[Length++] = C;
                }

                if (*Q != L'"') return FALSE;

                Out[Length] = L'\0';
                *P = Q + 1;
                return TRUE;
              }

              STATIC BOOLEAN TLAppColor(CONST CHAR16 **P, UINT32 *Color) {
                CHAR16 Hex[16];
                UINT32 Value = 0;

                if (!TLAppQuoted(P, Hex, 16))
                  return FALSE;

                if (StrLen(Hex) != 7 || Hex[0] != L'#')
                  return FALSE;

                for (UINTN I = 1; I < 7; I++) {
                  CHAR16 C = Hex[I];
                  UINT32 Digit;

                  if (C >= L'0' && C <= L'9')
                    Digit = C - L'0';
                  else if (C >= L'a' && C <= L'f')
                    Digit = C - L'a' + 10;
                  else if (C >= L'A' && C <= L'F')
                    Digit = C - L'A' + 10;
                  else
                    return FALSE;

                  Value = (Value << 4) | Digit;
                }

                *Color = RGB(
                  (Value >> 16) & 255,
                             (Value >> 8) & 255,
                             Value & 255
                );

                return TRUE;
              }

              STATIC BOOLEAN TLAppAdd(
                TL_DRAW_KIND Kind,
                INT32 X,
                INT32 Y,
                INT32 W,
                INT32 H,
                UINT32 Color,
                CONST CHAR16 *Text
              ) {
                if (gTLDrawCommandCount >= TL_MAX_DRAW_COMMANDS)
                  return FALSE;

                TL_DRAW_COMMAND *Cmd =
                &gTLDrawCommands[gTLDrawCommandCount];

                Cmd->Kind = Kind;
                Cmd->X = X;
                Cmd->Y = Y;
                Cmd->W = W;
                Cmd->H = H;
                Cmd->X2 = 0;
                Cmd->Y2 = 0;
                Cmd->VelocityX = 0;
                Cmd->VelocityY = 0;
                Cmd->Holdable = (gTLHoldMask & (1U << (UINT32)Kind)) != 0;
                Cmd->Color = Color;
                Cmd->Text[0] = L'\0';

                if (Text &&
                  StrCpyS(Cmd->Text, TL_DRAW_TEXT_CAPACITY, Text)
                  != RETURN_SUCCESS)
                  return FALSE;

                gTLDrawCommandCount++;
                return TRUE;
              }

              STATIC VOID TLAppError(UINT32 Line, CONST CHAR16 *Reason) {
                CHAR16 Message[64];

                UnicodeSPrint(
                  Message, sizeof(Message),
                              L"TexLag error on line %u", Line
                );

                gTextTermWin.IsVisible = TRUE;
                gTextTermWin.IsMinimized = FALSE;
                BringToFront(&gTextTermWin);

                TerminalPrint(Message);
                TerminalPrint(Reason);
                gRedrawWindows = TRUE;
              }

              STATIC VOID TLAppRemoveComment(CHAR16 *Line) {
                BOOLEAN InString = FALSE;
                BOOLEAN Escaped = FALSE;

                for (UINTN I = 0; Line[I]; I++) {
                  CHAR16 C = Line[I];

                  if (Escaped) {
                    Escaped = FALSE;
                    continue;
                  }

                  if (InString && C == L'\\') {
                    Escaped = TRUE;
                    continue;
                  }

                  if (C == L'"') {
                    InString = !InString;
                    continue;
                  }

                  if (!InString && C == L'/' && Line[I + 1] == L'/') {
                    Line[I] = L'\0';
                    return;
                  }
                }
              }

              STATIC VOID RunTexLagGraphicsProgram(VOID) {
                CHAR16 Line[512];
                UINTN Source = 0;
                UINT32 LineNumber = 1;

                gTLDrawCommandCount = 0;
                gTLWindowBackground = RGB(24,31,45);
                gTLHoldMask = 0;
                gTLPhysicsEnabled = FALSE;
                gTLHeldCommand = -1;

                gTexLagAppWin.IsVisible = FALSE;
                gTexLagAppWin.IsMinimized = FALSE;

                StrCpyS(gTexLagAppWin.Title, 64, L"TexLag App");

                gTermLineCount = 0;
                gTextTermWin.IsVisible = TRUE;
                gTextTermWin.IsMinimized = FALSE;
                BringToFront(&gTextTermWin);

                TerminalPrint(L"TexLag graphics program starting.");

                if (gIDELen == 0) {
                  TerminalPrint(L"No source code to run.");
                  return;
                }

                while (Source < gIDELen) {
                  UINTN Length = 0;
                  BOOLEAN TooLong = FALSE;

                  while (Source < gIDELen &&
                    gIDEBuffer[Source] != L'\n') {
                    if (Length + 1 < sizeof(Line) / sizeof(Line[0]))
                      Line[Length++] = gIDEBuffer[Source];
                    else
                      TooLong = TRUE;

                    Source++;
                    }

                    if (Source < gIDELen && gIDEBuffer[Source] == L'\n')
                      Source++;

                  Line[Length] = L'\0';

                  if (TooLong) {
                    TLAppError(LineNumber, L"Line exceeds 511 characters.");
                    return;
                  }

                  TLAppRemoveComment(Line);

                  CONST CHAR16 *P = Line;
                  TLAppSkip(&P);

                  if (*P == L'\0') {
                    LineNumber++;
                    continue;
                  }

                  if (TLAppWord(&P, L"WINDOW")) {
                    TLAppSkip(&P);

                    if (*P != L'=') {
                      TLAppError(LineNumber, L"Expected WINDOW = TRUE or FALSE.");
                      return;
                    }

                    P++;
                    TLAppSkip(&P);

                    BOOLEAN Enabled;

                    if (TLAppWord(&P, L"TRUE"))
                      Enabled = TRUE;
                    else if (TLAppWord(&P, L"FALSE"))
                      Enabled = FALSE;
                    else {
                      TLAppError(LineNumber, L"Expected TRUE or FALSE.");
                      return;
                    }

                    if (!TLAppEnd(P)) {
                      TLAppError(LineNumber, L"Unexpected text after WINDOW.");
                      return;
                    }

                    gTexLagAppWin.IsVisible = Enabled;

                    if (Enabled) {
                      BringToFront(&gTexLagAppWin);
                    } else {
                      BringToFront(&gTextTermWin);
                    }

                  } else if (TLAppWord(&P, L"CLEAR")) {
                    if (!TLAppEnd(P)) {
                      TLAppError(LineNumber, L"Use CLEAR with no arguments.");
                      return;
                    }

                    /* Remove all previously queued graphics and restore the default background. */
                    gTLDrawCommandCount = 0;
                    gTLWindowBackground = RGB(24,31,45);

                  } else if (TLAppWord(&P, L"WAIT")) {
                    INT32 Seconds;

                    if (!TLAppInteger(&P, &Seconds) ||
                      !TLAppEnd(P) || Seconds < 0 || Seconds > 3600) {
                      TLAppError(LineNumber,
                                 L"Use WAIT seconds (0 through 3600).");
                      return;
                      }

                      if (Seconds > 0)
                        gBS->Stall((UINTN)Seconds * 1000000U);

                  } else if (TLAppWord(&P, L"PHYSICS")) {
                    BOOLEAN Enabled;

                    if (TLAppWord(&P, L"TRUE"))
                      Enabled = TRUE;
                    else if (TLAppWord(&P, L"FALSE"))
                      Enabled = FALSE;
                    else {
                      TLAppError(LineNumber,
                                 L"Use PHYSICS TRUE or PHYSICS FALSE.");
                      return;
                    }

                    if (!TLAppEnd(P)) {
                      TLAppError(LineNumber,
                                 L"Unexpected text after PHYSICS.");
                      return;
                    }

                    gTLPhysicsEnabled = Enabled;

                    if (!Enabled) {
                      for (UINTN I = 0; I < gTLDrawCommandCount; I++) {
                        if (gTLDrawCommands[I].Kind == TL_DRAW_BALL) {
                          gTLDrawCommands[I].VelocityX = 0;
                          gTLDrawCommands[I].VelocityY = 0;
                        }
                      }
                    }

                  } else if (TLAppWord(&P, L"TITLE")) {
                    CHAR16 Title[64];

                    if (!TLAppQuoted(&P, Title, 64) ||
                      !TLAppEnd(P)) {
                      TLAppError(LineNumber, L"Use TITLE \"Window Name\".");
                    return;
                      }

                      if (StrCpyS(gTexLagAppWin.Title, 64, Title)
                        != RETURN_SUCCESS) {
                        TLAppError(LineNumber, L"Window title is too long.");
                      return;
                        }

                  } else if (TLAppWord(&P, L"BACKGROUND")) {
                    UINT32 Color;

                    if (!TLAppColor(&P, &Color) || !TLAppEnd(P)) {
                      TLAppError(LineNumber, L"Use BACKGROUND \"#RRGGBB\".");
                      return;
                    }

                    gTLWindowBackground = Color;

                  } else if (TLAppWord(&P, L"TEXT")) {
                    INT32 X, Y;
                    CHAR16 Text[TL_DRAW_TEXT_CAPACITY];
                    UINT32 Color = RGB(255,255,255);

                    if (!gTexLagAppWin.IsVisible ||
                      !TLAppInteger(&P, &X) ||
                      !TLAppInteger(&P, &Y) ||
                      !TLAppQuoted(&P, Text, TL_DRAW_TEXT_CAPACITY)) {
                      TLAppError(LineNumber, L"Use TEXT x y \"message\".");
                    return;
                      }

                      TLAppSkip(&P);

                      if (*P && !TLAppColor(&P, &Color)) {
                        TLAppError(LineNumber, L"Invalid TEXT color.");
                        return;
                      }

                      if (!TLAppEnd(P) || X < 0 || X > 560 ||
                        Y < 0 || Y > 380) {
                        TLAppError(LineNumber, L"TEXT arguments are out of range.");
                      return;
                        }

                        if (!TLAppAdd(TL_DRAW_TEXT, X, Y, 0, 0, Color, Text)) {
                          TLAppError(LineNumber, L"Graphics command limit reached.");
                          return;
                        }

                  } else if (TLAppWord(&P, L"PIXEL")) {
                    INT32 X, Y;
                    UINT32 Color;

                    if (!gTexLagAppWin.IsVisible ||
                      !TLAppInteger(&P, &X) ||
                      !TLAppInteger(&P, &Y) ||
                      !TLAppColor(&P, &Color) ||
                      !TLAppEnd(P)) {
                      TLAppError(LineNumber,
                                 L"Use PIXEL x y \"#RRGGBB\".");
                      return;
                      }

                      if (X < 0 || X > 560 || Y < 0 || Y > 380) {
                        TLAppError(LineNumber, L"Pixel coordinates are out of range.");
                        return;
                      }

                      if (!TLAppAdd(TL_DRAW_RECT, X, Y, 1, 1, Color, NULL)) {
                        TLAppError(LineNumber, L"Graphics command limit reached.");
                        return;
                      }

                  } else if (TLAppWord(&P, L"RECT")) {
                    INT32 X, Y, W, H;
                    UINT32 Color;

                    if (!gTexLagAppWin.IsVisible ||
                      !TLAppInteger(&P, &X) ||
                      !TLAppInteger(&P, &Y) ||
                      !TLAppInteger(&P, &W) ||
                      !TLAppInteger(&P, &H) ||
                      !TLAppColor(&P, &Color) ||
                      !TLAppEnd(P)) {
                      TLAppError(LineNumber,
                                 L"Use RECT x y width height \"#RRGGBB\".");
                      return;
                      }

                      if (X < 0 || X > 560 || Y < 0 || Y > 380 ||
                        W < 1 || W > 580 || H < 1 || H > 390) {
                        TLAppError(LineNumber, L"Rectangle size is out of range.");
                      return;
                        }

                        if (!TLAppAdd(TL_DRAW_RECT, X, Y, W, H, Color, NULL)) {
                          TLAppError(LineNumber, L"Graphics command limit reached.");
                          return;
                        }

                  } else if (TLAppWord(&P, L"OUTLINE")) {
                    INT32 X, Y, W, H;
                    UINT32 Color;

                    if (!gTexLagAppWin.IsVisible ||
                      !TLAppInteger(&P, &X) ||
                      !TLAppInteger(&P, &Y) ||
                      !TLAppInteger(&P, &W) ||
                      !TLAppInteger(&P, &H) ||
                      !TLAppColor(&P, &Color) ||
                      !TLAppEnd(P)) {
                      TLAppError(LineNumber,
                                 L"Use OUTLINE x y width height \"#RRGGBB\".");
                      return;
                      }

                      if (X < 0 || X > 560 || Y < 0 || Y > 380 ||
                        W < 1 || W > 580 || H < 1 || H > 390) {
                        TLAppError(LineNumber, L"Outline size is out of range.");
                      return;
                        }

                        if (!TLAppAdd(TL_DRAW_OUTLINE, X, Y, W, H, Color, NULL)) {
                          TLAppError(LineNumber, L"Graphics command limit reached.");
                          return;
                        }

                  } else if (TLAppWord(&P, L"CIRCLE")) {
                    INT32 X, Y, Radius;
                    UINT32 Color;

                    if (!gTexLagAppWin.IsVisible ||
                      !TLAppInteger(&P, &X) ||
                      !TLAppInteger(&P, &Y) ||
                      !TLAppInteger(&P, &Radius) ||
                      !TLAppColor(&P, &Color) ||
                      !TLAppEnd(P)) {
                      TLAppError(LineNumber,
                                 L"Use CIRCLE x y radius \"#RRGGBB\".");
                      return;
                      }

                      if (X < 0 || X > 560 || Y < 0 || Y > 380 ||
                        Radius < 1 || Radius > 180) {
                        TLAppError(LineNumber, L"Circle size is out of range.");
                      return;
                        }

                        if (!TLAppAdd(TL_DRAW_CIRCLE, X, Y, Radius, 0, Color, NULL)) {
                          TLAppError(LineNumber, L"Graphics command limit reached.");
                          return;
                        }

                  } else if (TLAppWord(&P, L"BALL")) {
                    INT32 X, Y, Radius;
                    UINT32 Color;

                    if (!gTexLagAppWin.IsVisible ||
                      !TLAppInteger(&P, &X) ||
                      !TLAppInteger(&P, &Y) ||
                      !TLAppInteger(&P, &Radius) ||
                      !TLAppColor(&P, &Color) ||
                      !TLAppEnd(P)) {
                      TLAppError(LineNumber,
                                 L"Use BALL x y radius \"#RRGGBB\".");
                      return;
                      }

                      if (X < 0 || X > 560 || Y < 0 || Y > 380 ||
                        Radius < 2 || Radius > 120) {
                        TLAppError(LineNumber, L"Ball size or position is out of range.");
                      return;
                        }

                        if (!TLAppAdd(TL_DRAW_BALL, X, Y, Radius, 0, Color, NULL)) {
                          TLAppError(LineNumber, L"Graphics command limit reached.");
                          return;
                        }

                  } else if (TLAppWord(&P, L"ELLIPSE")) {
                    INT32 X, Y, RadiusX, RadiusY;
                    UINT32 Color;

                    if (!gTexLagAppWin.IsVisible ||
                      !TLAppInteger(&P, &X) ||
                      !TLAppInteger(&P, &Y) ||
                      !TLAppInteger(&P, &RadiusX) ||
                      !TLAppInteger(&P, &RadiusY) ||
                      !TLAppColor(&P, &Color) ||
                      !TLAppEnd(P)) {
                      TLAppError(LineNumber,
                                 L"Use ELLIPSE x y radiusX radiusY \"#RRGGBB\".");
                      return;
                      }

                      if (X < 0 || X > 560 || Y < 0 || Y > 380 ||
                        RadiusX < 1 || RadiusX > 180 ||
                        RadiusY < 1 || RadiusY > 180) {
                        TLAppError(LineNumber, L"Ellipse size is out of range.");
                      return;
                        }

                        if (!TLAppAdd(
                          TL_DRAW_ELLIPSE, X, Y, RadiusX, RadiusY,
                          Color, NULL)) {
                          TLAppError(LineNumber, L"Graphics command limit reached.");
                        return;
                          }

                  } else if (TLAppWord(&P, L"LINE")) {
                    INT32 X1, Y1, X2, Y2;
                    UINT32 Color;

                    if (!gTexLagAppWin.IsVisible ||
                      !TLAppInteger(&P, &X1) ||
                      !TLAppInteger(&P, &Y1) ||
                      !TLAppInteger(&P, &X2) ||
                      !TLAppInteger(&P, &Y2) ||
                      !TLAppColor(&P, &Color) ||
                      !TLAppEnd(P)) {
                      TLAppError(LineNumber,
                                 L"Use LINE x1 y1 x2 y2 \"#RRGGBB\".");
                      return;
                      }

                      if (X1 < 0 || X1 > 560 || X2 < 0 || X2 > 560 ||
                        Y1 < 0 || Y1 > 380 || Y2 < 0 || Y2 > 380) {
                        TLAppError(LineNumber, L"Line coordinates are out of range.");
                      return;
                        }

                        if (!TLAppAdd(TL_DRAW_LINE, X1, Y1, X2, Y2, Color, NULL)) {
                          TLAppError(LineNumber, L"Graphics command limit reached.");
                          return;
                        }

                  } else if (TLAppWord(&P, L"TRIANGLE")) {
                    INT32 X1, Y1, X2, Y2, X3, Y3;
                    UINT32 Color;

                    if (!gTexLagAppWin.IsVisible ||
                      !TLAppInteger(&P, &X1) ||
                      !TLAppInteger(&P, &Y1) ||
                      !TLAppInteger(&P, &X2) ||
                      !TLAppInteger(&P, &Y2) ||
                      !TLAppInteger(&P, &X3) ||
                      !TLAppInteger(&P, &Y3) ||
                      !TLAppColor(&P, &Color) ||
                      !TLAppEnd(P)) {
                      TLAppError(LineNumber,
                                 L"Use TRIANGLE x1 y1 x2 y2 x3 y3 \"#RRGGBB\".");
                      return;
                      }

                      if (X1 < 0 || X1 > 560 || X2 < 0 || X2 > 560 ||
                        X3 < 0 || X3 > 560 ||
                        Y1 < 0 || Y1 > 380 || Y2 < 0 || Y2 > 380 ||
                        Y3 < 0 || Y3 > 380) {
                        TLAppError(LineNumber,
                                   L"Triangle coordinates are out of range.");
                        return;
                        }

                        if (!TLAppAdd(
                          TL_DRAW_TRIANGLE, X1, Y1, X2, Y2, Color, NULL)) {
                          TLAppError(LineNumber, L"Graphics command limit reached.");
                        return;
                          }

                          gTLDrawCommands[gTLDrawCommandCount - 1].X2 = X3;
                          gTLDrawCommands[gTLDrawCommandCount - 1].Y2 = Y3;

                  } else if (TLAppWord(&P, L"HOLD")) {
                    UINT32 HoldMask = 0;

                    if (TLAppWord(&P, L"BALL"))
                      HoldMask = (1U << TL_DRAW_BALL);
                    else if (TLAppWord(&P, L"CIRCLE"))
                      HoldMask = (1U << TL_DRAW_CIRCLE);
                    else if (TLAppWord(&P, L"RECT"))
                      HoldMask = (1U << TL_DRAW_RECT);
                    else if (TLAppWord(&P, L"OUTLINE"))
                      HoldMask = (1U << TL_DRAW_OUTLINE);
                    else if (TLAppWord(&P, L"ELLIPSE"))
                      HoldMask = (1U << TL_DRAW_ELLIPSE);
                    else if (TLAppWord(&P, L"LINE"))
                      HoldMask = (1U << TL_DRAW_LINE);
                    else if (TLAppWord(&P, L"TRIANGLE"))
                      HoldMask = (1U << TL_DRAW_TRIANGLE);
                    else if (TLAppWord(&P, L"ALL"))
                      HoldMask =
                      (1U << TL_DRAW_RECT) |
                      (1U << TL_DRAW_OUTLINE) |
                      (1U << TL_DRAW_CIRCLE) |
                      (1U << TL_DRAW_BALL) |
                      (1U << TL_DRAW_ELLIPSE) |
                      (1U << TL_DRAW_LINE) |
                      (1U << TL_DRAW_TRIANGLE);
                    else {
                      TLAppError(LineNumber,
                                 L"Use HOLD BALL, CIRCLE, RECT, OUTLINE, ELLIPSE, LINE, TRIANGLE, or ALL.");
                      return;
                    }

                    if (!TLAppEnd(P)) {
                      TLAppError(LineNumber,
                                 L"Unexpected text after HOLD shape.");
                      return;
                    }

                    gTLHoldMask |= HoldMask;

                    for (UINTN I = 0; I < gTLDrawCommandCount; I++) {
                      if (HoldMask & (1U << (UINT32)gTLDrawCommands[I].Kind))
                        gTLDrawCommands[I].Holdable = TRUE;
                    }

                  } else {
                    TLAppError(LineNumber,
                               L"Unknown graphics command. Check the spelling.");
                    return;
                  }

                  LineNumber++;
                }

                gRedrawWindows = TRUE;

                if (gTexLagAppWin.IsVisible)
                  BringToFront(&gTexLagAppWin);
                else
                  BringToFront(&gTextTermWin);

                TerminalPrint(L"TexLag graphics program finished.");
              }

              VOID RenderTexLagApp(UEFI_WINDOW *Win) {
                DrawWindowTitleBar(Win);

                INT32 BodyX = Win->X + 4;
                INT32 BodyY = Win->Y + 30;
                INT32 BodyW = Win->W - 8;
                INT32 BodyH = Win->H - 34;

                DrawRect(
                  BodyX, BodyY, BodyW, BodyH,
                  gTLWindowBackground
                );

                INT32 OldClipX0 = gClipX0;
                INT32 OldClipY0 = gClipY0;
                INT32 OldClipX1 = gClipX1;
                INT32 OldClipY1 = gClipY1;

                gClipX0 = BodyX;
                gClipY0 = BodyY;
                gClipX1 = BodyX + BodyW;
                gClipY1 = BodyY + BodyH;

                INT32 OriginX = Win->X + 12;
                INT32 OriginY = Win->Y + 38;

                for (UINTN I = 0; I < gTLDrawCommandCount; I++) {
                  TL_DRAW_COMMAND *Cmd = &gTLDrawCommands[I];

                  if (Cmd->Kind == TL_DRAW_TEXT) {
                    DrawString(
                      Cmd->Text,
                      OriginX + Cmd->X,
                      OriginY + Cmd->Y,
                      Cmd->Color
                    );
                  } else if (Cmd->Kind == TL_DRAW_RECT) {
                    DrawRect(
                      OriginX + Cmd->X,
                      OriginY + Cmd->Y,
                      Cmd->W,
                      Cmd->H,
                      Cmd->Color
                    );
                  } else if (Cmd->Kind == TL_DRAW_OUTLINE) {
                    DrawRect(
                      OriginX + Cmd->X,
                      OriginY + Cmd->Y,
                      Cmd->W,
                      1,
                      Cmd->Color
                    );
                    DrawRect(
                      OriginX + Cmd->X,
                      OriginY + Cmd->Y + Cmd->H - 1,
                      Cmd->W,
                      1,
                      Cmd->Color
                    );
                    DrawRect(
                      OriginX + Cmd->X,
                      OriginY + Cmd->Y,
                      1,
                      Cmd->H,
                      Cmd->Color
                    );
                    DrawRect(
                      OriginX + Cmd->X + Cmd->W - 1,
                      OriginY + Cmd->Y,
                      1,
                      Cmd->H,
                      Cmd->Color
                    );
                  } else if (Cmd->Kind == TL_DRAW_CIRCLE ||
                    Cmd->Kind == TL_DRAW_BALL) {
                    INT32 Radius = Cmd->W;

                  for (INT32 DY = -Radius; DY <= Radius; DY++) {
                    INT32 Remaining =
                    Radius * Radius - DY * DY;
                    INT32 DX = 0;

                    while ((DX + 1) * (DX + 1) <= Remaining)
                      DX++;

                    DrawRect(
                      OriginX + Cmd->X - DX,
                      OriginY + Cmd->Y + DY,
                      DX * 2 + 1,
                      1,
                      Cmd->Color
                    );
                  }

                  if (Cmd->Kind == TL_DRAW_BALL && Radius >= 4) {
                    DrawRect(
                      OriginX + Cmd->X - Radius / 3,
                      OriginY + Cmd->Y - Radius / 3,
                      3, 3, RGB(255,255,255)
                    );
                  }
                    } else if (Cmd->Kind == TL_DRAW_ELLIPSE) {
                      INT32 RadiusX = Cmd->W;
                      INT32 RadiusY = Cmd->H;
                      INT64 RadiusX2 = (INT64)RadiusX * RadiusX;
                      INT64 RadiusY2 = (INT64)RadiusY * RadiusY;

                      for (INT32 DY = -RadiusY; DY <= RadiusY; DY++) {
                        INT64 Remaining =
                        RadiusY2 - (INT64)DY * DY;
                        INT64 Limit = RadiusX2 * Remaining;
                        INT32 DX = 0;

                        while ((INT64)(DX + 1) * (DX + 1) * RadiusY2
                          <= Limit) {
                          DX++;
                          }

                          DrawRect(
                            OriginX + Cmd->X - DX,
                            OriginY + Cmd->Y + DY,
                            DX * 2 + 1,
                            1,
                            Cmd->Color
                          );
                      }
                    } else if (Cmd->Kind == TL_DRAW_LINE) {
                      INT32 X0 = Cmd->X;
                      INT32 Y0 = Cmd->Y;
                      INT32 X1 = Cmd->W;
                      INT32 Y1 = Cmd->H;
                      INT32 DX = X1 >= X0 ? X1 - X0 : X0 - X1;
                      INT32 SX = X0 < X1 ? 1 : -1;
                      INT32 DY = Y1 >= Y0 ? Y0 - Y1 : Y1 - Y0;
                      INT32 SY = Y0 < Y1 ? 1 : -1;
                      INT32 Error = DX + DY;

                      for (;;) {
                        DrawRect(
                          OriginX + X0,
                          OriginY + Y0,
                          1,
                          1,
                          Cmd->Color
                        );

                        if (X0 == X1 && Y0 == Y1)
                          break;

                        INT32 TwiceError = Error * 2;

                        if (TwiceError >= DY) {
                          Error += DY;
                          X0 += SX;
                        }

                        if (TwiceError <= DX) {
                          Error += DX;
                          Y0 += SY;
                        }
                      }
                    } else if (Cmd->Kind == TL_DRAW_TRIANGLE) {
                      INT32 AX[3] = { Cmd->X, Cmd->W, Cmd->X2 };
                      INT32 AY[3] = { Cmd->Y, Cmd->H, Cmd->Y2 };
                      INT32 BX[3] = { Cmd->W, Cmd->X2, Cmd->X };
                      INT32 BY[3] = { Cmd->H, Cmd->Y2, Cmd->Y };

                      INT32 MinY = AY[0];
                      INT32 MaxY = AY[0];

                      for (INT32 I = 1; I < 3; I++) {
                        if (AY[I] < MinY) MinY = AY[I];
                        if (AY[I] > MaxY) MaxY = AY[I];
                      }

                      for (INT32 Y = MinY; Y < MaxY; Y++) {
                        INT32 Intersections[3];
                        INT32 Count = 0;

                        for (INT32 Edge = 0; Edge < 3; Edge++) {
                          if ((AY[Edge] <= Y && BY[Edge] > Y) ||
                            (BY[Edge] <= Y && AY[Edge] > Y)) {
                            Intersections[Count++] =
                            AX[Edge] +
                            (Y - AY[Edge]) * (BX[Edge] - AX[Edge]) /
                            (BY[Edge] - AY[Edge]);
                            }
                        }

                        if (Count == 2) {
                          INT32 Left = Intersections[0];
                          INT32 Right = Intersections[1];

                          if (Left > Right) {
                            INT32 Temp = Left;
                            Left = Right;
                            Right = Temp;
                          }

                          DrawRect(
                            OriginX + Left,
                            OriginY + Y,
                            Right - Left + 1,
                            1,
                            Cmd->Color
                          );
                        }
                      }
                    }
                }

                gClipX0 = OldClipX0;
                gClipY0 = OldClipY0;
                gClipX1 = OldClipX1;
                gClipY1 = OldClipY1;
              }

              STATIC BOOLEAN TLPointInTriangle(
                INT32 PX, INT32 PY,
                INT32 AX, INT32 AY,
                INT32 BX, INT32 BY,
                INT32 CX, INT32 CY
              ) {
                INT64 D1 = (INT64)(PX - BX) * (AY - BY) -
                (INT64)(AX - BX) * (PY - BY);
                INT64 D2 = (INT64)(PX - CX) * (BY - CY) -
                (INT64)(BX - CX) * (PY - CY);
                INT64 D3 = (INT64)(PX - AX) * (CY - AY) -
                (INT64)(CX - AX) * (PY - AY);

                BOOLEAN HasNegative = (D1 < 0) || (D2 < 0) || (D3 < 0);
                BOOLEAN HasPositive = (D1 > 0) || (D2 > 0) || (D3 > 0);

                return !(HasNegative && HasPositive);
              }

              STATIC BOOLEAN TLCommandHitTest(
                CONST TL_DRAW_COMMAND *Cmd,
                INT32 X,
                INT32 Y
              ) {
                if (!Cmd) return FALSE;

                if (Cmd->Kind == TL_DRAW_RECT || Cmd->Kind == TL_DRAW_OUTLINE) {
                  return X >= Cmd->X && Y >= Cmd->Y &&
                  X < Cmd->X + Cmd->W && Y < Cmd->Y + Cmd->H;
                }

                if (Cmd->Kind == TL_DRAW_CIRCLE || Cmd->Kind == TL_DRAW_BALL) {
                  INT64 DX = X - Cmd->X;
                  INT64 DY = Y - Cmd->Y;
                  INT64 Radius = Cmd->W;
                  return DX * DX + DY * DY <= Radius * Radius;
                }

                if (Cmd->Kind == TL_DRAW_ELLIPSE) {
                  INT64 DX = X - Cmd->X;
                  INT64 DY = Y - Cmd->Y;
                  INT64 RX2 = (INT64)Cmd->W * Cmd->W;
                  INT64 RY2 = (INT64)Cmd->H * Cmd->H;
                  return DX * DX * RY2 + DY * DY * RX2 <= RX2 * RY2;
                }

                if (Cmd->Kind == TL_DRAW_LINE) {
                  INT32 MinX = Cmd->X < Cmd->W ? Cmd->X : Cmd->W;
                  INT32 MaxX = Cmd->X > Cmd->W ? Cmd->X : Cmd->W;
                  INT32 MinY = Cmd->Y < Cmd->H ? Cmd->Y : Cmd->H;
                  INT32 MaxY = Cmd->Y > Cmd->H ? Cmd->Y : Cmd->H;
                  return X >= MinX - 5 && X <= MaxX + 5 &&
                  Y >= MinY - 5 && Y <= MaxY + 5;
                }

                if (Cmd->Kind == TL_DRAW_TRIANGLE) {
                  return TLPointInTriangle(
                    X, Y,
                    Cmd->X, Cmd->Y,
                    Cmd->W, Cmd->H,
                    Cmd->X2, Cmd->Y2
                  );
                }

                return FALSE;
              }

              STATIC VOID TLMoveCommand(
                TL_DRAW_COMMAND *Cmd,
                INT32 DX,
                INT32 DY
              ) {
                Cmd->X += DX;
                Cmd->Y += DY;

                if (Cmd->Kind == TL_DRAW_LINE ||
                  Cmd->Kind == TL_DRAW_TRIANGLE) {
                  Cmd->W += DX;
                Cmd->H += DY;
                  }

                  if (Cmd->Kind == TL_DRAW_TRIANGLE) {
                    Cmd->X2 += DX;
                    Cmd->Y2 += DY;
                  }
              }

              STATIC INT32 TLClampVelocity(INT32 Value) {
                if (Value < -12) return -12;
                if (Value > 12) return 12;
                return Value;
              }

              STATIC VOID UpdateTexLagApp(
                BOOLEAN LeftClick,
                BOOLEAN LastLeftClick
              ) {
                if (!gTexLagAppWin.IsVisible || gTexLagAppWin.IsMinimized) {
                  gTLHeldCommand = -1;
                  return;
                }

                INT32 OriginX = gTexLagAppWin.X + 12;
                INT32 OriginY = gTexLagAppWin.Y + 38;
                INT32 LocalX = gMouseX - OriginX;
                INT32 LocalY = gMouseY - OriginY;

                if (LeftClick && !LastLeftClick &&
                  IsTopWindow(&gTexLagAppWin) &&
                  !gTexLagAppWin.IsDragging &&
                  IsInRect(
                    gMouseX, gMouseY,
                    gTexLagAppWin.X + 4,
                    gTexLagAppWin.Y + 30,
                    gTexLagAppWin.W - 8,
                    gTexLagAppWin.H - 34
                  )) {
                  gTLHeldCommand = -1;

                for (INT32 I = (INT32)gTLDrawCommandCount - 1; I >= 0; I--) {
                  TL_DRAW_COMMAND *Cmd = &gTLDrawCommands[I];

                  if (Cmd->Holdable && TLCommandHitTest(Cmd, LocalX, LocalY)) {
                    gTLHeldCommand = I;
                    gTLHoldOffsetX = LocalX - Cmd->X;
                    gTLHoldOffsetY = LocalY - Cmd->Y;
                    gTLDragLastX = LocalX;
                    gTLDragLastY = LocalY;
                    Cmd->VelocityX = 0;
                    Cmd->VelocityY = 0;
                    break;
                  }
                }
                  }

                  if (!LeftClick)
                    gTLHeldCommand = -1;

                if (LeftClick && gTLHeldCommand >= 0) {
                  if ((UINTN)gTLHeldCommand < gTLDrawCommandCount) {
                    TL_DRAW_COMMAND *Cmd = &gTLDrawCommands[gTLHeldCommand];
                    INT32 TargetX = LocalX - gTLHoldOffsetX;
                    INT32 TargetY = LocalY - gTLHoldOffsetY;
                    INT32 DX = TargetX - Cmd->X;
                    INT32 DY = TargetY - Cmd->Y;

                    if (DX != 0 || DY != 0) {
                      TLMoveCommand(Cmd, DX, DY);
                      Cmd->VelocityX = TLClampVelocity(LocalX - gTLDragLastX);
                      Cmd->VelocityY = TLClampVelocity(LocalY - gTLDragLastY);
                      gTLDragLastX = LocalX;
                      gTLDragLastY = LocalY;
                      gRedrawWindows = TRUE;
                    }
                  } else {
                    gTLHeldCommand = -1;
                  }
                }

                if (!gTLPhysicsEnabled)
                  return;

                INT32 CanvasMaxX = gTexLagAppWin.W - 32;
                INT32 CanvasMaxY = gTexLagAppWin.H - 52;

                for (UINTN I = 0; I < gTLDrawCommandCount; I++) {
                  TL_DRAW_COMMAND *Cmd = &gTLDrawCommands[I];

                  if (Cmd->Kind != TL_DRAW_BALL)
                    continue;

                  if (LeftClick && gTLHeldCommand == (INT32)I)
                    continue;

                  INT32 OldX = Cmd->X;
                  INT32 OldY = Cmd->Y;
                  INT32 Radius = Cmd->W;
                  INT32 MinX = Radius;
                  INT32 MinY = Radius;
                  INT32 MaxX = CanvasMaxX - Radius;
                  INT32 MaxY = CanvasMaxY - Radius;

                  Cmd->X += Cmd->VelocityX;
                  Cmd->Y += Cmd->VelocityY;

                  if (Cmd->VelocityY < 8)
                    Cmd->VelocityY++;

                  if (Cmd->VelocityX > 0) Cmd->VelocityX--;
                  else if (Cmd->VelocityX < 0) Cmd->VelocityX++;

                  if (Cmd->X < MinX) {
                    Cmd->X = MinX;
                    Cmd->VelocityX = -Cmd->VelocityX / 2;
                  } else if (Cmd->X > MaxX) {
                    Cmd->X = MaxX;
                    Cmd->VelocityX = -Cmd->VelocityX / 2;
                  }

                  if (Cmd->Y < MinY) {
                    Cmd->Y = MinY;
                    if (Cmd->VelocityY < 0)
                      Cmd->VelocityY = -Cmd->VelocityY / 2;
                  } else if (Cmd->Y > MaxY) {
                    Cmd->Y = MaxY;
                    if (Cmd->VelocityY > 1)
                      Cmd->VelocityY = -(Cmd->VelocityY * 3) / 4;
                    else
                      Cmd->VelocityY = 0;
                  }

                  if (Cmd->X != OldX || Cmd->Y != OldY)
                    gRedrawWindows = TRUE;
                }
              }

              BOOLEAN InputTexLagApp(
                UEFI_WINDOW *Win,
                INT32 MX,
                INT32 MY,
                BOOLEAN Click,
                BOOLEAN Last
              ) {
                (VOID)Win;
                (VOID)MX;
                (VOID)MY;
                (VOID)Click;
                (VOID)Last;
                return TRUE;
              }

              STATIC BOOLEAN IDEIsTexLagFile(VOID) {
                UINTN Len = StrLen(gIDEFileName);

                if (Len < 3) return FALSE;

                CONST CHAR16 *Ext = &gIDEFileName[Len - 3];

                return Ext[0] == L'.' &&
                (Ext[1] == L't' || Ext[1] == L'T') &&
                (Ext[2] == L'l' || Ext[2] == L'L');
              }

              STATIC BOOLEAN IDEIsKeyword(CONST CHAR16 *Word) {
                if (IDEIsTexLagFile()) {
                  CONST CHAR16 *TexLagKeywords[] = {
                    L"PRINT", L"print", L"Print",
                    L"LET", L"let", L"Let",
                    L"VAR", L"var", L"Var",
                    L"IF", L"if", L"If",
                    L"ELSE", L"else", L"Else",
                    L"WHILE", L"while", L"While",
                    L"FOR", L"for", L"For",
                    L"RETURN", L"return", L"Return",
                    L"TRUE", L"true", L"True",
                    L"FALSE", L"false", L"False",
                    L"CLEAR", L"clear", L"Clear",
                    L"WAIT", L"wait", L"Wait",
                    L"WINDOW", L"window", L"Window",
                    L"TITLE", L"title", L"Title",
                    L"BACKGROUND", L"background", L"Background",
                    L"TEXT", L"text", L"Text",
                    L"PIXEL", L"pixel", L"Pixel",
                    L"RECT", L"rect", L"Rect",
                    L"OUTLINE", L"outline", L"Outline",
                    L"CIRCLE", L"circle", L"Circle",
                    L"BALL", L"ball", L"Ball",
                    L"PHYSICS", L"physics", L"Physics",
                    L"HOLD", L"hold", L"Hold",
                    L"ELLIPSE", L"ellipse", L"Ellipse",
                    L"LINE", L"line", L"Line",
                    L"TRIANGLE", L"triangle", L"Triangle"
                  };

                  UINTN Count =
                  sizeof(TexLagKeywords) / sizeof(TexLagKeywords[0]);

                  for (UINTN i = 0; i < Count; i++) {
                    if (StrCmp(Word, TexLagKeywords[i]) == 0)
                      return TRUE;
                  }

                  return FALSE;
                }

                CONST CHAR16 *Keywords[] = {
                  L"if",L"else",L"for",L"while",L"return",
                  L"static",L"const",L"VOID",L"BOOLEAN",
                  L"UINT8",L"UINT16",L"UINT32",L"UINTN",
                  L"EFI_STATUS",L"EFIAPI",L"STATIC",
                  L"TRUE",L"FALSE",L"NULL"
                };

                UINTN Count = sizeof(Keywords) / sizeof(Keywords[0]);

                for (UINTN i = 0; i < Count; i++) {
                  if (StrCmp(Word, Keywords[i]) == 0)
                    return TRUE;
                }

                return FALSE;
              }

              STATIC VOID DrawIDEWord(CONST CHAR16 *Word, INT32 X, INT32 Y) {
                UINT32 Color = IDEIsKeyword(Word) ? NEW_APP_COLOR_ACCENT : COLOR_TEXT;
                DrawString(Word, X, Y, Color);
              }

              VOID RenderMiniIDE(UEFI_WINDOW *Win) {
                DrawWindowTitleBar(Win);
                INT32 X = Win->X + 8;
                INT32 Y = Win->Y + 34;
                DrawRect(X,Y,Win->W-16,30,COLOR_TOOLBAR_BG);
                DrawButton(X+4,Y+5,50,20,L"New",COLOR_WIN_BORDER,COLOR_TEXT);
                DrawButton(X+60,Y+5,50,20,L"Open",COLOR_WIN_BORDER,COLOR_TEXT);
                DrawButton(X+116,Y+5,50,20,L"Save",COLOR_TITLE_ACTIVE,COLOR_TEXT);
                DrawButton(X+172,Y+5,50,20,L"Run",NEW_APP_COLOR_GOOD,COLOR_TEXT);
                DrawString(gIDEFileName,X+240,Y+11,COLOR_TEXT);
                INT32 EditorX = X;
                INT32 EditorY = Y + 34;
                INT32 LineNumberW = 40;
                DrawRect(EditorX,EditorY,Win->W-16,Win->H-66,COLOR_CANVAS);
                DrawRect(EditorX,EditorY,LineNumberW,Win->H-66,NEW_APP_COLOR_PANEL);
                UINTN Line = 1;
                INT32 CurX = EditorX + LineNumberW + 8;
                INT32 CurY = EditorY + 6;

                for (UINTN i = 0; i < gIDELen; ) {
                  CHAR16 Ch = gIDEBuffer[i];

                  if (Ch == L'\n') {
                    CHAR16 LineBuf[16];
                    UnicodeSPrint(LineBuf,sizeof(LineBuf),L"%u",(UINT32)Line);
                    DrawString(LineBuf,EditorX + 6,CurY,RGB(100,116,139));

                    Line++;
                    CurX = EditorX + LineNumberW + 8;
                    CurY += CharH() + 4;
                    i++;
                    continue;
                  }

                  /* Highlight // comments. */
                  if (Ch == L'/' &&
                    i + 1 < gIDELen &&
                    gIDEBuffer[i + 1] == L'/') {
                    while (i < gIDELen && gIDEBuffer[i] != L'\n') {
                      DrawChar(gIDEBuffer[i],CurX,CurY,RGB(100,116,139));
                      CurX += CharW();
                      i++;
                    }
                    continue;
                    }

                    /* Highlight double-quoted strings. */
                    if (Ch == L'"') {
                      UINT32 StringColor = RGB(234,179,8);

                      DrawChar(gIDEBuffer[i],CurX,CurY,StringColor);
                      CurX += CharW();
                      i++;

                      while (i < gIDELen &&
                        gIDEBuffer[i] != L'"' &&
                        gIDEBuffer[i] != L'\n') {
                        if (gIDEBuffer[i] == L'\\' &&
                          i + 1 < gIDELen &&
                          gIDEBuffer[i + 1] != L'\n') {
                          DrawChar(gIDEBuffer[i],CurX,CurY,StringColor);
                        CurX += CharW();
                      i++;

                      DrawChar(gIDEBuffer[i],CurX,CurY,StringColor);
                      CurX += CharW();
                      i++;
                          } else {
                            DrawChar(gIDEBuffer[i],CurX,CurY,StringColor);
                            CurX += CharW();
                            i++;
                          }
                        }

                        if (i < gIDELen && gIDEBuffer[i] == L'"') {
                          DrawChar(gIDEBuffer[i],CurX,CurY,StringColor);
                          CurX += CharW();
                          i++;
                        }
                        continue;
                    }

                    /* Highlight numeric tokens. */
                    if (Ch >= L'0' && Ch <= L'9') {
                      while (i < gIDELen) {
                        Ch = gIDEBuffer[i];

                        BOOLEAN IsNumberChar =
                        (Ch >= L'0' && Ch <= L'9') ||
                        (Ch >= L'a' && Ch <= L'z') ||
                        (Ch >= L'A' && Ch <= L'Z') ||
                        Ch == L'.' || Ch == L'_';

                        if (!IsNumberChar) break;

                        DrawChar(Ch,CurX,CurY,RGB(56,189,248));
                        CurX += CharW();
                        i++;
                      }
                      continue;
                    }

                    /* Collect identifiers and apply the current language's keywords. */
                    BOOLEAN IsWordStart =
                    (Ch >= L'a' && Ch <= L'z') ||
                    (Ch >= L'A' && Ch <= L'Z') ||
                    Ch == L'_';

                    if (IsWordStart) {
                      CHAR16 Word[64];
                      UINTN WordLen = 0;

                      while (i < gIDELen) {
                        Ch = gIDEBuffer[i];

                        BOOLEAN IsWordChar =
                        (Ch >= L'a' && Ch <= L'z') ||
                        (Ch >= L'A' && Ch <= L'Z') ||
                        (Ch >= L'0' && Ch <= L'9') ||
                        Ch == L'_';

                        if (!IsWordChar) break;

                        if (WordLen < 63)
                          Word[WordLen++] = Ch;

                        i++;
                      }

                      Word[WordLen] = L'\0';
                      DrawIDEWord(Word,CurX,CurY);
                      CurX += (INT32)WordLen * CharW();
                      continue;
                    }

                    DrawChar(Ch,CurX,CurY,COLOR_TEXT);
                    CurX += CharW();
                    i++;
                }

                CHAR16 LastLineBuf[16];
                UnicodeSPrint(LastLineBuf,sizeof(LastLineBuf),L"%u",(UINT32)Line);
                DrawString(LastLineBuf,EditorX + 6,CurY,RGB(100,116,139));
                DrawRect(CurX,CurY,CharW(),CharH()+2,COLOR_CURSOR);
                if (gIDEDirty) DrawString(L"Modified",X+6,Win->Y+Win->H-22,NEW_APP_COLOR_WARN);
                else           DrawString(L"Ready",X+6,Win->Y+Win->H-22,NEW_APP_COLOR_GOOD);
              }

              BOOLEAN InputMiniIDE(UEFI_WINDOW *Win,INT32 MX,INT32 MY,BOOLEAN Click,BOOLEAN Last) {
                INT32 X = Win->X + 8;
                INT32 Y = Win->Y + 34;
                if (!Click || Last) return TRUE;
                if (IsInRect(MX,MY,X+4,Y+5,50,20)) {
                  gIDEBuffer[0] = L'\0'; gIDELen = 0; gIDECursor = 0;
                  StrCpyS(gIDEFileName,64,L"main.c");
                  gIDEDirty = FALSE;
                  return TRUE;
                }
                if (IsInRect(MX,MY,X+60,Y+5,50,20)) {
                  FileDialogOpen(FILEDLG_OPEN, FD_P_IDE_LOAD);
                  return TRUE;
                }
                if (IsInRect(MX,MY,X+116,Y+5,50,20)) {
                  FileDialogOpen(FILEDLG_SAVE, FD_P_IDE_SAVE);
                  return TRUE;
                }
                if (IsInRect(MX,MY,X+172,Y+5,50,20)) {
                  RunTexLagGraphicsProgram();
                  return TRUE;
                }
                return TRUE;
              }

              VOID RenderHelp(UEFI_WINDOW *Win) {
                DrawWindowTitleBar(Win);

                INT32 X = Win->X + 10;
                INT32 Y = Win->Y + 34;

                DrawRect(X, Y, Win->W - 20, 28, COLOR_TOOLBAR_BG);

                DrawButton(X + 4,   Y + 4, 54, 20, L"Top",
                           COLOR_WIN_BORDER, COLOR_TEXT);
                DrawButton(X + 62,  Y + 4, 54, 20, L"Up",
                           COLOR_WIN_BORDER, COLOR_TEXT);
                DrawButton(X + 120, Y + 4, 54, 20, L"Down",
                           COLOR_WIN_BORDER, COLOR_TEXT);
                DrawButton(X + 178, Y + 4, 64, 20, L"Bottom",
                           COLOR_WIN_BORDER, COLOR_TEXT);

                INT32 RowH = CharH() + 4;
                INT32 ViewH = Win->H - 104;

                UINTN VisibleLines =
                (ViewH > 0) ? (UINTN)(ViewH / RowH) : 1;

                if (VisibleLines == 0) VisibleLines = 1;

                UINTN MaxScroll =
                (HELP_LINE_COUNT > VisibleLines)
                ? HELP_LINE_COUNT - VisibleLines : 0;

                if (gHelpScroll > MaxScroll)
                  gHelpScroll = MaxScroll;

                INT32 ViewY = Y + 32;

                DrawRect(X, ViewY, Win->W - 20, ViewH, COLOR_CANVAS);

                for (UINTN Row = 0;
                     Row < VisibleLines &&
                     gHelpScroll + Row < HELP_LINE_COUNT;
                Row++) {

                  CONST CHAR16 *Line = gHelpLines[gHelpScroll + Row];
                  UINT32 Ink = COLOR_TEXT;

                  if (gHelpScroll + Row == 0)
                    Ink = NEW_APP_COLOR_GOOD;
                  else if (Line[0] == L'[')
                    Ink = NEW_APP_COLOR_ACCENT;

                  if (Line[0] != L'\0') {
                    DrawString(Line, X + 8,
                               ViewY + 4 + (INT32)Row * RowH, Ink);
                  }
                }

                CHAR16 Status[80];

                UINTN First = gHelpScroll + 1;
                UINTN LastLine = gHelpScroll + VisibleLines;

                if (LastLine > HELP_LINE_COUNT)
                  LastLine = HELP_LINE_COUNT;

                UnicodeSPrint(Status, sizeof(Status),
                              L"Lines %u-%u of %u | Use Up/Down buttons",
                              (UINT32)First, (UINT32)LastLine,
                              (UINT32)HELP_LINE_COUNT);

                DrawString(Status, X + 4,
                           Win->Y + Win->H - 22,
                           RGB(148,163,184));
              }

              BOOLEAN InputHelp(UEFI_WINDOW *Win,
                                INT32 MX, INT32 MY,
                                BOOLEAN Click, BOOLEAN Last) {

                if (!Click || Last) return TRUE;

                INT32 X = Win->X + 10;
                INT32 Y = Win->Y + 34;

                INT32 RowH = CharH() + 4;
                INT32 ViewH = Win->H - 104;

                UINTN VisibleLines =
                (ViewH > 0) ? (UINTN)(ViewH / RowH) : 1;

                if (VisibleLines == 0) VisibleLines = 1;

                UINTN MaxScroll =
                (HELP_LINE_COUNT > VisibleLines)
                ? HELP_LINE_COUNT - VisibleLines : 0;

                if (IsInRect(MX, MY, X + 4, Y + 4, 54, 20)) {
                  gHelpScroll = 0;

                } else if (IsInRect(MX, MY, X + 62, Y + 4, 54, 20)) {
                  gHelpScroll =
                  (gHelpScroll > 5) ? gHelpScroll - 5 : 0;

                } else if (IsInRect(MX, MY, X + 120, Y + 4, 54, 20)) {
                  gHelpScroll += 5;

                  if (gHelpScroll > MaxScroll)
                    gHelpScroll = MaxScroll;

                } else if (IsInRect(MX, MY, X + 178, Y + 4, 64, 20)) {
                  gHelpScroll = MaxScroll;
                }

                gRedrawWindows = TRUE;
                return TRUE;
                                }

                                STATIC CONST UINT8 gTetrisPieces[7][4][4][4] = {
                                  { {{0,0,0,0},{1,1,1,1},{0,0,0,0},{0,0,0,0}}, {{0,1,0,0},{0,1,0,0},{0,1,0,0},{0,1,0,0}},
                                  {{0,0,0,0},{1,1,1,1},{0,0,0,0},{0,0,0,0}}, {{0,1,0,0},{0,1,0,0},{0,1,0,0},{0,1,0,0}} },
                                  { {{0,1,1,0},{0,1,1,0},{0,0,0,0},{0,0,0,0}}, {{0,1,1,0},{0,1,1,0},{0,0,0,0},{0,0,0,0}},
                                  {{0,1,1,0},{0,1,1,0},{0,0,0,0},{0,0,0,0}}, {{0,1,1,0},{0,1,1,0},{0,0,0,0},{0,0,0,0}} },
                                  { {{0,1,0,0},{1,1,1,0},{0,0,0,0},{0,0,0,0}}, {{0,1,0,0},{0,1,1,0},{0,1,0,0},{0,0,0,0}},
                                  {{0,0,0,0},{1,1,1,0},{0,1,0,0},{0,0,0,0}}, {{0,1,0,0},{1,1,0,0},{0,1,0,0},{0,0,0,0}} },
                                  { {{0,1,1,0},{1,1,0,0},{0,0,0,0},{0,0,0,0}}, {{1,0,0,0},{1,1,0,0},{0,1,0,0},{0,0,0,0}},
                                  {{0,1,1,0},{1,1,0,0},{0,0,0,0},{0,0,0,0}}, {{1,0,0,0},{1,1,0,0},{0,1,0,0},{0,0,0,0}} },
                                  { {{1,1,0,0},{0,1,1,0},{0,0,0,0},{0,0,0,0}}, {{0,1,0,0},{1,1,0,0},{1,0,0,0},{0,0,0,0}},
                                  {{1,1,0,0},{0,1,1,0},{0,0,0,0},{0,0,0,0}}, {{0,1,0,0},{1,1,0,0},{1,0,0,0},{0,0,0,0}} },
                                  { {{1,0,0,0},{1,1,1,0},{0,0,0,0},{0,0,0,0}}, {{0,1,1,0},{0,1,0,0},{0,1,0,0},{0,0,0,0}},
                                  {{1,1,1,0},{0,0,1,0},{0,0,0,0},{0,0,0,0}}, {{0,1,0,0},{0,1,0,0},{1,1,0,0},{0,0,0,0}} },
                                  { {{0,0,1,0},{1,1,1,0},{0,0,0,0},{0,0,0,0}}, {{0,1,0,0},{0,1,0,0},{0,1,1,0},{0,0,0,0}},
                                  {{1,1,1,0},{1,0,0,0},{0,0,0,0},{0,0,0,0}}, {{1,1,0,0},{0,1,0,0},{0,1,0,0},{0,0,0,0}} }
                                };

                                STATIC UINT32 TetrisRandom(VOID) { gTetrisRandomState = gTetrisRandomState*1664525u + 1013904223u; return gTetrisRandomState; }

                                STATIC UINT32 TetrisCellColor(UINT8 Cell) {
                                  switch (Cell) {
                                    case 1: return RGB(34,211,238);
                                    case 2: return RGB(250,204,21);
                                    case 3: return RGB(168,85,247);
                                    case 4: return RGB(34,197,94);
                                    case 5: return RGB(239,68,68);
                                    case 6: return RGB(59,130,246);
                                    case 7: return RGB(249,115,22);
                                  }
                                  return COLOR_CANVAS;
                                }

                                STATIC BOOLEAN TetrisCollision(INT32 PX, INT32 PY, UINT8 Piece, UINT8 Rotation) {
                                  for (INT32 y = 0; y < 4; y++) for (INT32 x = 0; x < 4; x++) {
                                    if (!gTetrisPieces[Piece][Rotation][y][x]) continue;
                                    INT32 BX = PX + x;
                                    INT32 BY = PY + y;
                                    if (BX < 0 || BX >= TETRIS_W || BY >= TETRIS_H) return TRUE;
                                    if (BY >= 0 && gTetrisBoard[BY][BX]) return TRUE;
                                  }
                                  return FALSE;
                                }

                                STATIC VOID TetrisMove(INT32 DX) {
                                  if (gTetrisGameOver) return;
                                  if (!TetrisCollision(gTetrisX+DX,gTetrisY,gTetrisPiece,gTetrisRotation)) gTetrisX += DX;
                                }

                                STATIC VOID TetrisRotate(VOID) {
                                  if (gTetrisGameOver) return;
                                  UINT8 NewRotation = (UINT8)((gTetrisRotation + 1) & 3);
                                  if (!TetrisCollision(gTetrisX,gTetrisY,gTetrisPiece,NewRotation)) gTetrisRotation = NewRotation;
                                }

                                STATIC VOID TetrisLockPiece(VOID) {
                                  for (INT32 y = 0; y < 4; y++) for (INT32 x = 0; x < 4; x++) {
                                    if (!gTetrisPieces[gTetrisPiece][gTetrisRotation][y][x]) continue;
                                    INT32 BX = gTetrisX + x;
                                    INT32 BY = gTetrisY + y;
                                    if (BX >= 0 && BX < TETRIS_W && BY >= 0 && BY < TETRIS_H)
                                      gTetrisBoard[BY][BX] = gTetrisPiece + 1;
                                  }
                                }

                                STATIC VOID TetrisClearLines(VOID) {
                                  UINT32 Cleared = 0;
                                  for (INT32 y = TETRIS_H - 1; y >= 0; y--) {
                                    BOOLEAN Full = TRUE;
                                    for (INT32 x = 0; x < TETRIS_W; x++) if (!gTetrisBoard[y][x]) { Full = FALSE; break; }
                                    if (Full) {
                                      for (INT32 yy = y; yy > 0; yy--)
                                        for (INT32 x = 0; x < TETRIS_W; x++) gTetrisBoard[yy][x] = gTetrisBoard[yy-1][x];
                                        for (INT32 x = 0; x < TETRIS_W; x++) gTetrisBoard[0][x] = 0;
                                        Cleared++;
                                      y++;
                                    }
                                  }
                                  if (Cleared) {
                                    gTetrisLines += Cleared;
                                    switch (Cleared) { case 1: gTetrisScore+=100; break; case 2: gTetrisScore+=300; break;
                                      case 3: gTetrisScore+=500; break; case 4: gTetrisScore+=800; break; }
                                      gTetrisLevel = 1 + (gTetrisLines / 10);
                                  }
                                }

                                STATIC VOID TetrisSpawn(VOID) {
                                  gTetrisPiece = gTetrisNextPiece;
                                  gTetrisNextPiece = (UINT8)(TetrisRandom() % 7);
                                  gTetrisX = 3;
                                  gTetrisY = 0;
                                  gTetrisRotation = 0;
                                  if (TetrisCollision(gTetrisX,gTetrisY,gTetrisPiece,gTetrisRotation)) gTetrisGameOver = TRUE;
                                }

                                VOID ResetTetris(VOID) {
                                  EFI_TIME TetrisTime;
                                  gBS->SetMem(gTetrisBoard, sizeof(gTetrisBoard), 0);
                                  gTetrisScore = 0;
                                  gTetrisLines = 0;
                                  gTetrisLevel = 1;
                                  gTetrisGameOver = FALSE;
                                  if (!EFI_ERROR(gRT->GetTime(&TetrisTime, NULL))) gTetrisLastSecond = TetrisTime.Second;
                                  else gTetrisLastSecond = 0;
                                  gTetrisPiece = (UINT8)(TetrisRandom() % 7);
                                  gTetrisNextPiece = (UINT8)(TetrisRandom() % 7);
                                  gTetrisX = 3;
                                  gTetrisY = 0;
                                  gTetrisRotation = 0;
                                }

                                VOID UpdateTetris(VOID) {
                                  if (gTetrisGameOver) return;
                                  if (!TetrisCollision(gTetrisX,gTetrisY+1,gTetrisPiece,gTetrisRotation)) gTetrisY++;
                                  else { TetrisLockPiece(); TetrisClearLines(); TetrisSpawn(); }
                                }

                                VOID RenderTetris(UEFI_WINDOW *Win) {
                                  DrawWindowTitleBar(Win);
                                  INT32 X = Win->X + 12;
                                  INT32 Y = Win->Y + 38;
                                  CHAR16 Buf[64];
                                  UnicodeSPrint(Buf,sizeof(Buf),L"Score: %d",gTetrisScore);
                                  DrawString(Buf,X,Y,COLOR_TEXT);
                                  UnicodeSPrint(Buf,sizeof(Buf),L"Lines: %d",gTetrisLines);
                                  DrawString(Buf,X+100,Y,COLOR_TEXT);
                                  UnicodeSPrint(Buf,sizeof(Buf),L"Level: %d",gTetrisLevel);
                                  DrawString(Buf,X+200,Y,COLOR_TEXT);
                                  INT32 Cell = 20;
                                  INT32 BoardX = X;
                                  INT32 BoardY = Y + 20;
                                  DrawRect(BoardX-2,BoardY-2,TETRIS_W*Cell+4,TETRIS_H*Cell+4,COLOR_WIN_BORDER);
                                  for (INT32 y = 0; y < TETRIS_H; y++) for (INT32 x = 0; x < TETRIS_W; x++)
                                    DrawRect(BoardX+x*Cell,BoardY+y*Cell,Cell-1,Cell-1,TetrisCellColor(gTetrisBoard[y][x]));
                                  if (!gTetrisGameOver) {
                                    for (INT32 y = 0; y < 4; y++) for (INT32 x = 0; x < 4; x++) {
                                      if (!gTetrisPieces[gTetrisPiece][gTetrisRotation][y][x]) continue;
                                      INT32 BX = gTetrisX + x;
                                      INT32 BY = gTetrisY + y;
                                      if (BX >= 0 && BX < TETRIS_W && BY >= 0 && BY < TETRIS_H)
                                        DrawRect(BoardX+BX*Cell,BoardY+BY*Cell,Cell-1,Cell-1,TetrisCellColor(gTetrisPiece+1));
                                    }
                                  }
                                  INT32 SideX = BoardX + TETRIS_W*Cell + 18;
                                  DrawString(L"NEXT",SideX,BoardY,COLOR_TEXT);
                                  for (INT32 y = 0; y < 4; y++) for (INT32 x = 0; x < 4; x++)
                                    if (gTetrisPieces[gTetrisNextPiece][0][y][x])
                                      DrawRect(SideX+x*16,BoardY+18+y*16,15,15,TetrisCellColor(gTetrisNextPiece+1));
                                  DrawString(L"LEFT / RIGHT",SideX,BoardY+100,COLOR_TEXT);
                                  DrawString(L"UP = ROTATE",SideX,BoardY+116,COLOR_TEXT);
                                  DrawString(L"DOWN = DROP",SideX,BoardY+132,COLOR_TEXT);
                                  DrawButton(X,Win->Y+Win->H-34,80,24,L"Restart",COLOR_TITLE_ACTIVE,COLOR_TEXT);
                                  if (gTetrisGameOver) DrawString(L"GAME OVER",BoardX+42,BoardY+180,RGB(239,68,68));
                                }

                                BOOLEAN InputTetris(UEFI_WINDOW *Win,INT32 MX,INT32 MY,BOOLEAN Click,BOOLEAN Last) {
                                  if (Click && !Last && IsInRect(MX,MY,Win->X+12,Win->Y+Win->H-34,80,24)) ResetTetris();
                                  return TRUE;
                                }

                                VOID RenderImageViewer(UEFI_WINDOW *Win) {
                                  DrawWindowTitleBar(Win);
                                  INT32 X = Win->X + 8;
                                  INT32 Y = Win->Y + 34;
                                  DrawButton(X,Y,65,22,L"Open",COLOR_TITLE_ACTIVE,COLOR_TEXT);
                                  DrawButton(X+70,Y,65,22,L"1x",COLOR_TOOLBAR_BG,COLOR_TEXT);
                                  DrawButton(X+140,Y,65,22,L"2x",COLOR_TOOLBAR_BG,COLOR_TEXT);
                                  DrawString(gImageViewerFileName,X+220,Y+7,COLOR_TEXT);
                                  INT32 FrameX = X + 10;
                                  INT32 FrameY = Y + 34;
                                  DrawRect(FrameX-2,FrameY-2,PAINT_W+4,PAINT_H+4,COLOR_WIN_BORDER);
                                  if (!gImageViewerLoaded) {
                                    DrawString(L"No image loaded.",FrameX+65,FrameY+80,RGB(148,163,184));
                                    DrawString(L"Open a .pnt file.",FrameX+65,FrameY+100,RGB(100,116,139));
                                    return;
                                  }
                                  for (INT32 py = 0; py < PAINT_H; py++) for (INT32 px = 0; px < PAINT_W; px++) {
                                    UINT32 C = gImageViewerCanvas[py*PAINT_W+px];
                                    if (gImageViewerZoom == 1) FastDrawPixel(FrameX+px,FrameY+py,C);
                                    else DrawRect(FrameX+px*2,FrameY+py*2,2,2,C);
                                  }
                                }

                                BOOLEAN InputImageViewer(UEFI_WINDOW *Win,INT32 MX,INT32 MY,BOOLEAN Click,BOOLEAN Last) {
                                  INT32 X = Win->X + 8;
                                  INT32 Y = Win->Y + 34;
                                  if (!Click || Last) return TRUE;
                                  if (IsInRect(MX,MY,X,Y,65,22)) {
                                    FileDialogOpen(FILEDLG_OPEN, FD_P_IMAGE_LOAD);
                                    return TRUE;
                                  }
                                  if (IsInRect(MX,MY,X+70,Y,65,22)) gImageViewerZoom = 1;
                                  if (IsInRect(MX,MY,X+140,Y,65,22)) gImageViewerZoom = 2;
                                  return TRUE;
                                }

                                STATIC BOOLEAN IsLeapYear(UINT16 Year) {
                                  return (((Year % 4) == 0 && (Year % 100) != 0) || ((Year % 400) == 0));
                                }

                                STATIC UINT8 DaysInMonth(UINT16 Year, UINT8 Month) {
                                  STATIC CONST UINT8 Days[] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
                                  if (Month == 2 && IsLeapYear(Year)) return 29;
                                  if (Month >= 1 && Month <= 12) return Days[Month - 1];
                                  return 30;
                                }

                                VOID RenderCommonApps(UEFI_WINDOW *Win) {
                                  DrawWindowTitleBar(Win);
                                  INT32 X = Win->X + 10;
                                  INT32 Y = Win->Y + 36;
                                  DrawButton(X,Y,82,24,L"Calendar",gCommonAppTab==COMMON_APP_CALENDAR?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG,COLOR_TEXT);
                                  DrawButton(X+86,Y,82,24,L"Clock",gCommonAppTab==COMMON_APP_CLOCK?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG,COLOR_TEXT);
                                  DrawButton(X+172,Y,82,24,L"Stopwatch",gCommonAppTab==COMMON_APP_STOPWATCH?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG,COLOR_TEXT);
                                  DrawButton(X+258,Y,82,24,L"About",gCommonAppTab==COMMON_APP_ABOUT?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG,COLOR_TEXT);
                                  INT32 ContentY = Y + 38;
                                  DrawRect(X,ContentY,Win->W-20,Win->H-86,COLOR_CANVAS);
                                  if (gCommonAppTab == COMMON_APP_CALENDAR) {
                                    EFI_TIME Time;
                                    if (!gCalendarInitialized) {
                                      if (!EFI_ERROR(gRT->GetTime(&Time, NULL))) {
                                        gCalendarYear = Time.Year; gCalendarMonth = Time.Month; gCalendarSelectedDay = Time.Day;
                                      }
                                      gCalendarInitialized = TRUE;
                                    }
                                    CHAR16 Header[64];
                                    UnicodeSPrint(Header,sizeof(Header),L"%04d / %02d",gCalendarYear,gCalendarMonth);
                                    DrawString(Header,X+90,ContentY+8,COLOR_TEXT);
                                    DrawButton(X+10,ContentY+4,55,22,L"<",COLOR_TOOLBAR_BG,COLOR_TEXT);
                                    DrawButton(X+230,ContentY+4,55,22,L">",COLOR_TOOLBAR_BG,COLOR_TEXT);
                                    CONST CHAR16 *Days[] = { L"Su",L"Mo",L"Tu",L"We",L"Th",L"Fr",L"Sa" };
                                    INT32 GridX = X + 12;
                                    INT32 GridY = ContentY + 38;
                                    for (INT32 i = 0; i < 7; i++) DrawString(Days[i],GridX+i*36,GridY,RGB(148,163,184));
                                    UINT16 YR = gCalendarYear;
                                    UINT8 MO = gCalendarMonth;
                                    UINT16 yy = YR;
                                    UINT8 mm = MO;
                                    if (mm < 3) { mm += 12; yy--; }
                                    INT32 WDay = (1 + (13 * (mm + 1)) / 5 + yy + yy/4 - yy/100 + yy/400) % 7;
                                    WDay = (WDay + 6) % 7;
                                    UINT8 MonthDays = DaysInMonth(gCalendarYear, gCalendarMonth);
                                    for (UINT8 Day = 1; Day <= MonthDays; Day++) {
                                      INT32 Pos = WDay + Day - 1;
                                      INT32 Col = Pos % 7;
                                      INT32 Row = Pos / 7;
                                      INT32 DX = GridX + Col * 36;
                                      INT32 DY = GridY + 18 + Row * 25;
                                      UINT32 BG = (Day == gCalendarSelectedDay) ? COLOR_TITLE_ACTIVE : COLOR_TOOLBAR_BG;
                                      DrawRect(DX,DY,28,20,BG);
                                      CHAR16 DayBuf[8];
                                      UnicodeSPrint(DayBuf,sizeof(DayBuf),L"%d",Day);
                                      DrawString(DayBuf,DX+10,DY+6,COLOR_TEXT);
                                    }
                                  } else if (gCommonAppTab == COMMON_APP_CLOCK) {
                                    EFI_TIME Time;
                                    if (!EFI_ERROR(gRT->GetTime(&Time, NULL))) {
                                      CHAR16 Buf[32];
                                      UnicodeSPrint(Buf,sizeof(Buf),L"%02d:%02d:%02d",Time.Hour,Time.Minute,Time.Second);
                                      DrawString(Buf,X+35,ContentY+45,NEW_APP_COLOR_GOOD);
                                      UnicodeSPrint(Buf,sizeof(Buf),L"%02d/%02d/%04d",Time.Day,Time.Month,Time.Year);
                                      DrawString(Buf,X+75,ContentY+75,COLOR_TEXT);
                                      DrawString(L"UEFI Real-Time Clock",X+72,ContentY+105,RGB(148,163,184));
                                    }
                                  } else if (gCommonAppTab == COMMON_APP_STOPWATCH) {
                                    CHAR16 Buf[32];
                                    UINT32 Seconds = gStopwatchTicks;
                                    UINT32 Minutes = Seconds / 60;
                                    Seconds %= 60;
                                    UnicodeSPrint(Buf,sizeof(Buf),L"%02d:%02d",Minutes,Seconds);
                                    DrawString(Buf,X+30,ContentY+20,NEW_APP_COLOR_GOOD);
                                    DrawButton(X+20,ContentY+60,80,24,gStopwatchRunning?L"Stop":L"Start",
                                               gStopwatchRunning?COLOR_BTN_CLOSE:NEW_APP_COLOR_GOOD,COLOR_TEXT);
                                    DrawButton(X+108,ContentY+60,80,24,L"Reset",COLOR_WIN_BORDER,COLOR_TEXT);
                                  } else {
                                    DrawString(L"UEFIText",X+12,ContentY+12,NEW_APP_COLOR_ACCENT);
                                    DrawString(L"Native UEFI desktop environment",X+12,ContentY+36,COLOR_TEXT);
                                    DrawString(L"x64 / GOP / UEFI",X+12,ContentY+54,RGB(148,163,184));
                                    DrawString(L"Made in UEFI C",X+12,ContentY+72,RGB(148,163,184));
                                    DrawString(L"Version 1.0",X+12,ContentY+90,RGB(148,163,184));
                                  }
                                }

                                BOOLEAN InputCommonApps(UEFI_WINDOW *Win,INT32 MX,INT32 MY,BOOLEAN Click,BOOLEAN Last) {
                                  INT32 X = Win->X + 10;
                                  INT32 Y = Win->Y + 36;
                                  if (!Click || Last) return TRUE;
                                  if (IsInRect(MX,MY,X,Y,82,24)) { gCommonAppTab = COMMON_APP_CALENDAR; return TRUE; }
                                  if (IsInRect(MX,MY,X+86,Y,82,24)) { gCommonAppTab = COMMON_APP_CLOCK; return TRUE; }
                                  if (IsInRect(MX,MY,X+172,Y,82,24)) { gCommonAppTab = COMMON_APP_STOPWATCH; return TRUE; }
                                  if (IsInRect(MX,MY,X+258,Y,82,24)) { gCommonAppTab = COMMON_APP_ABOUT; return TRUE; }
                                  if (gCommonAppTab == COMMON_APP_CALENDAR) {
                                    INT32 ContentY = Y + 38;
                                    if (IsInRect(MX,MY,X+10,ContentY+4,55,22)) {
                                      if (gCalendarMonth == 1) { gCalendarMonth = 12; gCalendarYear--; } else gCalendarMonth--;
                                      UINT8 MaxDay = DaysInMonth(gCalendarYear,gCalendarMonth);
                                      if (gCalendarSelectedDay > MaxDay) gCalendarSelectedDay = MaxDay;
                                      return TRUE;
                                    }
                                    if (IsInRect(MX,MY,X+230,ContentY+4,55,22)) {
                                      if (gCalendarMonth == 12) { gCalendarMonth = 1; gCalendarYear++; } else gCalendarMonth++;
                                      UINT8 MaxDay = DaysInMonth(gCalendarYear,gCalendarMonth);
                                      if (gCalendarSelectedDay > MaxDay) gCalendarSelectedDay = MaxDay;
                                      return TRUE;
                                    }
                                  }
                                  if (gCommonAppTab == COMMON_APP_STOPWATCH) {
                                    INT32 ContentY = Y + 38;
                                    if (IsInRect(MX,MY,X+20,ContentY+60,80,24)) {
                                      gStopwatchRunning = !gStopwatchRunning;
                                      if (gStopwatchRunning) {
                                        EFI_TIME StartTime;
                                        if (!EFI_ERROR(gRT->GetTime(&StartTime,NULL))) gStopwatchLastSecond = StartTime.Second;
                                      }
                                      return TRUE;
                                    }
                                    if (IsInRect(MX,MY,X+108,ContentY+60,80,24)) {
                                      gStopwatchTicks = 0; gStopwatchRunning = FALSE;
                                      EFI_TIME ResetTime;
                                      if (!EFI_ERROR(gRT->GetTime(&ResetTime,NULL))) gStopwatchLastSecond = ResetTime.Second;
                                      return TRUE;
                                    }
                                  }
                                  return TRUE;
                                }

                                STATIC VOID ClipboardAdd(CONST CHAR16 *Text) {
                                  if (!Text || Text[0] == L'\0') return;
                                  if (gClipboardCount >= CLIPBOARD_HISTORY) {
                                    for (UINTN i = 0; i < CLIPBOARD_HISTORY - 1; i++)
                                      gBS->CopyMem(gClipboardHistory[i],gClipboardHistory[i+1],sizeof(gClipboardHistory[i]));
                                    gClipboardCount = CLIPBOARD_HISTORY - 1;
                                  }
                                  StrCpyS(gClipboardHistory[gClipboardCount],CLIPBOARD_TEXT_MAX,Text);
                                  gClipboardCount++;
                                  gClipboardSelected = (INT32)gClipboardCount - 1;
                                }

                                VOID RenderClipboard(UEFI_WINDOW *Win) {
                                  DrawWindowTitleBar(Win);
                                  INT32 X = Win->X + 10;
                                  INT32 Y = Win->Y + 36;
                                  DrawButton(X,Y,120,24,L"Copy Editor",COLOR_TITLE_ACTIVE,COLOR_TEXT);
                                  DrawButton(X+125,Y,120,24,L"Copy Notes",COLOR_TOOLBAR_BG,COLOR_TEXT);
                                  DrawButton(X+250,Y,80,24,L"Clear",COLOR_BTN_CLOSE,COLOR_TEXT);
                                  DrawString(L"Clipboard History",X,Y+40,COLOR_TEXT);
                                  for (UINTN i = 0; i < gClipboardCount; i++) {
                                    INT32 RowY = Y + 60 + (INT32)i * 28;
                                    UINT32 BG = ((INT32)i == gClipboardSelected) ? COLOR_TITLE_ACTIVE : COLOR_TOOLBAR_BG;
                                    DrawRect(X,RowY,Win->W-20,23,BG);
                                    DrawString(gClipboardHistory[i],X+6,RowY+7,COLOR_TEXT);
                                  }
                                }

                                BOOLEAN InputClipboard(UEFI_WINDOW *Win,INT32 MX,INT32 MY,BOOLEAN Click,BOOLEAN Last) {
                                  INT32 X = Win->X + 10;
                                  INT32 Y = Win->Y + 36;
                                  if (!Click || Last) return TRUE;
                                  if (IsInRect(MX,MY,X,Y,120,24)) { ClipboardAdd(gTextBuffer); return TRUE; }
                                  if (IsInRect(MX,MY,X+125,Y,120,24)) { ClipboardAdd(gNotesBuffer); return TRUE; }
                                  if (IsInRect(MX,MY,X+250,Y,80,24)) { gClipboardCount = 0; gClipboardSelected = -1; return TRUE; }
                                  for (UINTN i = 0; i < gClipboardCount; i++) {
                                    INT32 RowY = Y + 60 + (INT32)i * 28;
                                    if (IsInRect(MX,MY,X,RowY,Win->W-20,23)) { gClipboardSelected = (INT32)i; return TRUE; }
                                  }
                                  return TRUE;
                                }

                                VOID RenderUnitConverter(UEFI_WINDOW *Win) {
                                  DrawWindowTitleBar(Win);
                                  INT32 X = Win->X + 10;
                                  INT32 Y = Win->Y + 36;
                                  DrawButton(X,Y,100,24,L"Bytes",gUnitMode==UNIT_BYTES?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG,COLOR_TEXT);
                                  DrawButton(X+105,Y,100,24,L"Temp",gUnitMode==UNIT_TEMPERATURE?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG,COLOR_TEXT);
                                  DrawRect(X,Y+40,220,26,COLOR_CANVAS);
                                  DrawString(gUnitInput,X+8,Y+48,COLOR_TEXT);
                                  if (gUnitMode == UNIT_BYTES) {
                                    UINT64 Value = StrDecimalToUintn(gUnitInput);
                                    CHAR16 Buf[64];
                                    UnicodeSPrint(Buf,sizeof(Buf),L"%d bytes",(UINT32)Value); DrawString(Buf,X,Y+82,COLOR_TEXT);
                                    UnicodeSPrint(Buf,sizeof(Buf),L"%d KB",(UINT32)(Value/1024)); DrawString(Buf,X,Y+100,NEW_APP_COLOR_ACCENT);
                                    UnicodeSPrint(Buf,sizeof(Buf),L"%d MB",(UINT32)(Value/(1024*1024))); DrawString(Buf,X,Y+118,NEW_APP_COLOR_GOOD);
                                    UnicodeSPrint(Buf,sizeof(Buf),L"%d GB",(UINT32)(Value/(1024*1024*1024))); DrawString(Buf,X,Y+136,NEW_APP_COLOR_WARN);
                                  } else {
                                    INT32 C = (INT32)StrDecimalToUintn(gUnitInput);
                                    INT32 F = (C * 9) / 5 + 32;
                                    INT32 BackC = ((C - 32) * 5) / 9;
                                    CHAR16 Buf[64];
                                    UnicodeSPrint(Buf,sizeof(Buf),L"%d C = %d F",C,F); DrawString(Buf,X,Y+86,COLOR_TEXT);
                                    UnicodeSPrint(Buf,sizeof(Buf),L"%d F -> %d C",C,BackC); DrawString(Buf,X,Y+108,NEW_APP_COLOR_ACCENT);
                                  }
                                  DrawString(L"Type number with keyboard.",X,Y+170,RGB(100,116,139));
                                }

                                BOOLEAN InputUnitConverter(UEFI_WINDOW *Win,INT32 MX,INT32 MY,BOOLEAN Click,BOOLEAN Last) {
                                  INT32 X = Win->X + 10;
                                  INT32 Y = Win->Y + 36;
                                  if (!Click || Last) return TRUE;
                                  if (IsInRect(MX,MY,X,Y,100,24)) { gUnitMode = UNIT_BYTES; return TRUE; }
                                  if (IsInRect(MX,MY,X+105,Y,100,24)) { gUnitMode = UNIT_TEMPERATURE; return TRUE; }
                                  return TRUE;
                                }

                                STATIC BOOLEAN SearchContains(CONST CHAR16 *Text, CONST CHAR16 *Query) {
                                  if (!Query || Query[0] == L'\0') return FALSE;
                                  for (UINTN i = 0; Text[i]; i++) {
                                    UINTN j = 0;
                                    while (Text[i+j] && Query[j] && Text[i+j] == Query[j]) j++;
                                    if (Query[j] == L'\0') return TRUE;
                                  }
                                  return FALSE;
                                }

                                STATIC VOID ExecuteFileSearch(VOID) {
                                  RefreshFileList();
                                  gSearchResultCount = 0;
                                  for (UINTN i = 0; i < gFileCount && gSearchResultCount < MAX_FILES; i++) {
                                    if (SearchContains(gFileList[i],gSearchQuery)) {
                                      StrCpyS(gSearchResults[gSearchResultCount],64,gFileList[i]);
                                      gSearchResultCount++;
                                    }
                                  }
                                  gSearchDone = TRUE;
                                }

                                VOID RenderSearch(UEFI_WINDOW *Win) {
                                  DrawWindowTitleBar(Win);
                                  INT32 X = Win->X + 10;
                                  INT32 Y = Win->Y + 36;
                                  DrawRect(X,Y,360,26,COLOR_CANVAS);
                                  DrawString(gSearchQuery,X+7,Y+8,COLOR_TEXT);
                                  DrawButton(X+370,Y,80,26,L"Search",COLOR_TITLE_ACTIVE,COLOR_TEXT);
                                  DrawString(gSearchDone?L"Results:":L"Enter filename to search",X,Y+42,COLOR_TEXT);
                                  for (UINTN i = 0; i < gSearchResultCount; i++) {
                                    DrawRect(X,Y+62+(INT32)i*22,360,20,COLOR_TOOLBAR_BG);
                                    DrawString(gSearchResults[i],X+6,Y+68+(INT32)i*22,COLOR_TEXT);
                                  }
                                }

                                BOOLEAN InputSearch(UEFI_WINDOW *Win,INT32 MX,INT32 MY,BOOLEAN Click,BOOLEAN Last) {
                                  INT32 X = Win->X + 10;
                                  INT32 Y = Win->Y + 36;
                                  if (!Click || Last) return TRUE;
                                  if (IsInRect(MX,MY,X+370,Y,80,26)) { ExecuteFileSearch(); return TRUE; }
                                  return TRUE;
                                }

                                typedef struct { UINT32 Frequency; UINT32 Duration; } MUSIC_NOTE;
                                #include "scarlet.h"
                                STATIC CONST MUSIC_NOTE gMusicSong0[] = {
                                  {523,120},{659,120},{784,120},{1047,220},{784,120},{659,120},{523,220},{0,80},
                                  {659,120},{784,120},{1047,180},{988,120},{784,120},{659,220},{0,100}
                                };
                                STATIC UINTN   gScarletIdx = 0;
                                STATIC UINT64  gScarletNoteEndTsc = 0;
                                STATIC BOOLEAN gScarletPlaying = FALSE;

                                VOID PlayMusicSong(UINTN Song) {
                                  if (Song == 0) {
                                    UINTN Count = sizeof(gMusicSong0) / sizeof(gMusicSong0[0]);
                                    gMusicPlaying = TRUE;
                                    for (UINTN i = 0; i < Count; i++) PlayTone(gMusicSong0[i].Frequency,gMusicSong0[i].Duration);
                                    gMusicPlaying = FALSE;
                                  }
                                }

                                VOID RenderMusic(UEFI_WINDOW *Win) {
                                  DrawWindowTitleBar(Win);
                                  INT32 X = Win->X + 12;
                                  INT32 Y = Win->Y + 40;
                                  DrawString(L"PC Speaker Music",X,Y,COLOR_TEXT);
                                  DrawString(L"Tiny UEFIText melody",X,Y+20,RGB(148,163,184));
                                  DrawButton(X,Y+55,130,28,L"Play Jingle",COLOR_TITLE_ACTIVE,COLOR_TEXT);
                                  DrawButton(X+140,Y+55,130,28,L"Scarlet Fire",NEW_APP_COLOR_GOOD,COLOR_TEXT);
                                  DrawButton(X+280,Y+55,100,28,L"Stop",COLOR_BTN_CLOSE,COLOR_TEXT);
                                  DrawString(gMusicPlaying?L"Playing jingle...":
                                  (gScarletPlaying?L"Scarlet Fire playing (async)":L"Ready."),
                                             X,Y+100,(gMusicPlaying||gScarletPlaying)?NEW_APP_COLOR_GOOD:COLOR_TEXT);
                                  DrawString(L"Uses the PC speaker through PIT.",X,Y+135,RGB(100,116,139));
                                  DrawString(L"Scarlet Fire plays in the background.",X,Y+150,RGB(100,116,139));
                                }

                                BOOLEAN InputMusic(UEFI_WINDOW *Win,INT32 MX,INT32 MY,BOOLEAN Click,BOOLEAN Last) {
                                  INT32 X = Win->X + 12;
                                  INT32 Y = Win->Y + 40;
                                  if (!Click || Last) return TRUE;
                                  if (IsInRect(MX,MY,X,Y+55,130,28)) { PlayMusicSong(0); return TRUE; }
                                  if (IsInRect(MX,MY,X+140,Y+55,130,28)) { ScarletFireStart(); return TRUE; }
                                  if (IsInRect(MX,MY,X+280,Y+55,100,28)) { ScarletFireStop(); return TRUE; }
                                  return TRUE;
                                }

                                STATIC VOID StartJumpscare(VOID) {
                                  gJumpscareActive = TRUE;
                                  gJumpscareElapsedMs = 0;
                                  gJumpscareRandom ^= 0x7A91C3E5;
                                  gJumpscareSoundPending = TRUE;
                                  gJumpscareMessage = FALSE;
                                  gJumpscareMessageTimer = 0;
                                }

                                STATIC VOID UpdateJumpscare(VOID) {
                                  if (gJumpscareMessage) {
                                    if (gJumpscareMessageTimer > 0) {
                                      gJumpscareMessageTimer--;
                                      if (gJumpscareMessageTimer == 0) {
                                        gJumpscareMessage = FALSE;
                                        gRT->ResetSystem(EfiResetShutdown,EFI_SUCCESS,0,NULL);
                                      }
                                    }
                                    return;
                                  }
                                  if (!gJumpscareActive) return;
                                  gJumpscareElapsedMs += 10;
                                  if ((JumpscareRandom() % 7) == 0) gJumpscareSoundPending = TRUE;
                                  if (gJumpscareElapsedMs >= 3000) {
                                    gJumpscareActive = FALSE;
                                    gJumpscareSoundPending = FALSE;
                                    gJumpscareMessage = TRUE;
                                    gJumpscareMessageTimer = 150;
                                  }
                                }

                                STATIC VOID PlayJumpscareBeep(VOID) {
                                  UINT32 Frequency;
                                  switch (JumpscareRandom() % 8) {
                                    case 0: Frequency = 80; break;
                                    case 1: Frequency = 130; break;
                                    case 2: Frequency = 220; break;
                                    case 3: Frequency = 440; break;
                                    case 4: Frequency = 660; break;
                                    case 5: Frequency = 900; break;
                                    case 6: Frequency = 1400; break;
                                    default: Frequency = 1900; break;
                                  }
                                  UINT32 Duration = 15 + (JumpscareRandom() % 70);
                                  PlayTone(Frequency,Duration);
                                }

                                STATIC VOID RenderJumpscare(VOID) {
                                  /* Use validated local dimensions for every modulo/division below. */
                                  UINT32 SafeWidth = gScreenWidth;
                                  UINT32 SafeHeight = gScreenHeight;
                                  if (SafeWidth < 2 || SafeHeight == 0)
                                    return;

                                  INT32 TileW = 16;
                                  INT32 TileH = 16;
                                  for (INT32 Y = 0; Y < (INT32)gScreenHeight; Y += TileH)
                                    for (INT32 X = 0; X < (INT32)gScreenWidth; X += TileW) {
                                      UINT32 R = JumpscareRandom() & 0xFF;
                                      UINT32 G = JumpscareRandom() & 0xFF;
                                      UINT32 B = JumpscareRandom() & 0xFF;
                                      UINT32 Mode = JumpscareRandom() % 6;
                                      if (Mode == 0) { R=0; G=0; B=0; }
                                      else if (Mode == 1) { R=255; G=255; B=255; }
                                      else if (Mode == 2) { R=255; G=0; B=0; }
                                      else if (Mode == 3) { R=0; G=255; B=0; }
                                      else if (Mode == 4) { R=0; G=0; B=255; }
                                      DrawRect(X,Y,TileW,TileH,RGB(R,G,B));
                                    }
                                    for (INT32 i = 0; i < 24; i++) {
                                      INT32 Y = (INT32)(JumpscareRandom() % SafeHeight);
                                      INT32 H = 1 + (INT32)(JumpscareRandom() % 14);
                                      INT32 X = (INT32)(JumpscareRandom() % SafeWidth);
                                      INT32 W = 20 + (INT32)(JumpscareRandom() % (SafeWidth / 2));
                                      UINT32 Color = RGB(JumpscareRandom()&0xFF,JumpscareRandom()&0xFF,JumpscareRandom()&0xFF);
                                      DrawRect(X,Y,W,H,Color);
                                    }
                                    if ((JumpscareRandom() % 9) == 0) {
                                      UINT32 FlashColor;
                                      switch (JumpscareRandom() % 5) {
                                        case 0: FlashColor = RGB(255,0,0); break;
                                        case 1: FlashColor = RGB(0,255,0); break;
                                        case 2: FlashColor = RGB(0,0,255); break;
                                        case 3: FlashColor = RGB(255,255,255); break;
                                        default: FlashColor = RGB(0,0,0); break;
                                      }
                                      DrawRect(0,0,gScreenWidth,gScreenHeight,FlashColor);
                                    }
                                }

                                STATIC VOID RenderJumpscareMessage(VOID) {
                                  DrawRect(0,0,gScreenWidth,gScreenHeight,RGB(0,0,0));
                                  INT32 X = 20;
                                  INT32 Y = 30;
                                  DrawString(L"UEFIText secret message:",X,Y,COLOR_TEXT);
                                  Y += 24;
                                  UINTN Count = sizeof(gJumpscareHexMessage) / sizeof(gJumpscareHexMessage[0]);
                                  for (UINTN i = 0; i < Count; i++) { DrawString(gJumpscareHexMessage[i],X,Y,RGB(100,255,100)); Y += 12; }
                                  DrawString(L"bye bye but the text is base16 hope it helps ;D n' ._.",X,Y+12,RGB(100,150,150));
                                }

                                VOID RenderEasterEgg(UEFI_WINDOW *Win) {
                                  DrawWindowTitleBar(Win);
                                  INT32 X = Win->X + 20;
                                  INT32 Y = Win->Y + 44;
                                  DrawString(L"CONGRATULATIONS.",X,Y,NEW_APP_COLOR_GOOD);
                                  DrawString(L"You found the forbidden UEFIText room.",X,Y+24,COLOR_TEXT);
                                  DrawString(L"._.",X+150,Y+65,RGB(255,255,255));
                                  DrawString(L"Nothing important is here.",X,Y+105,RGB(100,116,139));
                                  DrawString(L"...probably.",X,Y+125,RGB(100,116,139));
                                  DrawString(L"maybe do something else :D",X,Y+95,RGB(255,155,255));
                                  DrawButton(X+105,Y+160,100,25,L"Leave",COLOR_BTN_CLOSE,COLOR_TEXT);
                                }

                                BOOLEAN InputEasterEgg(UEFI_WINDOW *Win,INT32 MX,INT32 MY,BOOLEAN Click,BOOLEAN Last) {
                                  if (!Click || Last) return TRUE;
                                  if (IsInRect(MX,MY,Win->X+125,Win->Y+44+160,100,25)) {
                                    gEasterEggWin.IsVisible = FALSE;
                                    StartJumpscare();
                                    return TRUE;
                                  }
                                  return TRUE;
                                }

                                STATIC CONST UINT32 gAccentPaletteA[32] = {
                                  /* row 1 - blues / cyans */
                                  RGB(37,99,235),   RGB(59,130,246),  RGB(96,165,250),  RGB(147,197,253),
                                  RGB(8,145,178),   RGB(14,165,233),  RGB(56,189,248),  RGB(125,211,252),
                                  /* row 2 - greens */
                                  RGB(22,163,74),   RGB(34,197,94),   RGB(74,222,128),  RGB(134,239,172),
                                  RGB(16,185,129),  RGB(52,211,153),  RGB(110,231,183), RGB(167,243,208),
                                  /* row 3 - purples / magentas */
                                  RGB(124,58,237),  RGB(139,92,246),  RGB(167,139,250), RGB(196,181,253),
                                  RGB(192,38,211),  RGB(217,70,239),  RGB(232,121,249), RGB(240,171,252),
                                  /* row 4 - warm */
                                  RGB(220,38,38),   RGB(239,68,68),   RGB(248,113,113), RGB(252,165,165),
                                  RGB(234,88,12),   RGB(249,115,22),  RGB(251,146,60),  RGB(253,186,116)
                                };

                                STATIC CONST UINT32 gAccentPaletteB[32] = {
                                  /* row 1 - neutrals */
                                  RGB(15,23,42),    RGB(30,41,59),    RGB(51,65,85),    RGB(71,85,105),
                                  RGB(100,116,139), RGB(148,163,184), RGB(203,213,225), RGB(226,232,240),
                                  /* row 2 - pastels */
                                  RGB(254,202,202), RGB(253,230,138), RGB(187,247,208), RGB(191,219,254),
                                  RGB(221,214,254), RGB(251,207,232), RGB(254,215,170), RGB(204,251,241),
                                  /* row 3 - deep / rich */
                                  RGB(127,29,29),   RGB(120,53,15),   RGB(133,77,14),   RGB(63,98,18),
                                  RGB(20,83,45),    RGB(19,78,74),    RGB(12,74,110),   RGB(30,58,138),
                                  /* row 4 - vivid */
                                  RGB(255,0,0),     RGB(255,128,0),   RGB(255,255,0),   RGB(0,255,0),
                                  RGB(0,255,255),   RGB(0,128,255),   RGB(128,0,255),   RGB(255,0,255)
                                };

                                STATIC VOID DrawPaletteGrid(INT32 X, INT32 Y, CONST UINT32 *Palette, UINT32 Selected) {
                                  for (INT32 i = 0; i < 32; i++) {
                                    INT32 bx = X + (i % 8) * 48;
                                    INT32 by = Y + (i / 8) * 22;
                                    DrawRect(bx, by, 44, 18, Palette[i]);
                                    if (Selected == Palette[i]) {
                                      DrawRect(bx - 2, by - 2,  48, 2, COLOR_TEXT);
                                      DrawRect(bx - 2, by + 18, 48, 2, COLOR_TEXT);
                                      DrawRect(bx - 2, by,       2, 20, COLOR_TEXT);
                                      DrawRect(bx + 44, by,      2, 20, COLOR_TEXT);
                                    }
                                  }
                                }

                                VOID RenderSettings(UEFI_WINDOW *Win) {
                                  DrawWindowTitleBar(Win);
                                  INT32 X = Win->X + 10, Y = Win->Y + 36;
                                  DrawButton(X,     Y, 130, 24, L"Appearance", gSettingSection==0?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                  DrawButton(X+135, Y, 100, 24, L"Fonts",      gSettingSection==1?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                  DrawButton(X+240, Y, 120, 24, L"System",     gSettingSection==2?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                  INT32 CY = Y + 40;
                                  if (gSettingSection == 0) {
                                    DrawString(L"Wallpaper Mode", X, CY, COLOR_TEXT);
                                    DrawButton(X,     CY+20, 88, 22, L"Solid",   gWallpaperMode==0?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                    DrawButton(X+92,  CY+20, 88, 22, L"V-Grad",  gWallpaperMode==1?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                    DrawButton(X+184, CY+20, 88, 22, L"H-Grad",  gWallpaperMode==2?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                    DrawButton(X+276, CY+20, 88, 22, L"Checker", gWallpaperMode==3?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                    DrawButton(X+368, CY+20, 88, 22, L"Stripes", gWallpaperMode==4?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                    DrawButton(X,     CY+44, 88, 22, L"Diag",    gWallpaperMode==5?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                    DrawButton(X+92,  CY+44, 88, 22, L"Dots",    gWallpaperMode==6?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                    DrawButton(X+184, CY+44, 88, 22, L"Radial",  gWallpaperMode==7?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                    DrawButton(X+276, CY+44, 88, 22, L"Waves",   gWallpaperMode==8?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                    DrawButton(X+368, CY+44, 88, 22, L"Plasma",  gWallpaperMode==9?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                    DrawButton(X,     CY+68, 88, 22, L"Scroll",  gWallpaperMode==10?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                    DrawString(L"Accent A", X, CY+100, COLOR_TEXT);
                                    DrawPaletteGrid(X, CY+118, gAccentPaletteA, gWallpaperColor1);
                                    DrawString(L"Accent B", X, CY+220, COLOR_TEXT);
                                    DrawPaletteGrid(X, CY+238, gAccentPaletteB, gWallpaperColor2);
                                    DrawButton(X, CY+350, 130, 24, gWallpaperAnimate?L"Animate: ON":L"Animate: OFF",
                                               gWallpaperAnimate?NEW_APP_COLOR_GOOD:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                  }
                                  else if (gSettingSection == 1) {
                                    DrawString(L"Built-in font: original 8x8", X, CY, COLOR_TEXT);
                                    DrawString(L"Text scale", X, CY+36, COLOR_TEXT);
                                    DrawButton(X,     CY+54, 60, 24, L"1x", gFontScale==1?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                    DrawButton(X+64,  CY+54, 60, 24, L"2x", gFontScale==2?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                    DrawButton(X+128, CY+54, 60, 24, L"3x", gFontScale==3?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                    DrawString(L"Preview:", X, CY+100, COLOR_TEXT);
                                    DrawString(L"Hello World! 0123456789 !@#$%^&*()", X, CY+122, NEW_APP_COLOR_ACCENT);
                                  }
                                  else {
                                    DrawString(L"Clock Format", X, CY, COLOR_TEXT);
                                    DrawButton(X,     CY+20, 80, 24, L"12h", gSettingClock24h?COLOR_TOOLBAR_BG:COLOR_TITLE_ACTIVE, COLOR_TEXT);
                                    DrawButton(X+84,  CY+20, 80, 24, L"24h", gSettingClock24h?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                    DrawString(L"Mouse Speed", X, CY+58, COLOR_TEXT);
                                    DrawButton(X,     CY+76, 80, 24, L"Slow",   gSettingMouseSpeed==0?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                    DrawButton(X+84,  CY+76, 80, 24, L"Normal", gSettingMouseSpeed==1?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                    DrawButton(X+168, CY+76, 80, 24, L"Fast",   gSettingMouseSpeed==2?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG, COLOR_TEXT);

                                    DrawString(L"Theme Preset", X, CY+114, COLOR_TEXT);
                                    DrawButton(X,      CY+132, 88, 24, L"Slate",   COLOR_TOOLBAR_BG, COLOR_TEXT);
                                    DrawButton(X+92,   CY+132, 88, 24, L"Nord",    COLOR_TOOLBAR_BG, COLOR_TEXT);
                                    DrawButton(X+184,  CY+132, 88, 24, L"Dracula", COLOR_TOOLBAR_BG, COLOR_TEXT);
                                    DrawButton(X+276,  CY+132, 88, 24, L"Paper",   COLOR_TOOLBAR_BG, COLOR_TEXT);
                                    DrawButton(X+368,  CY+132, 88, 24, L"BeOS",    COLOR_TOOLBAR_BG, COLOR_TEXT);

                                    DrawButton(X,      CY+210, 100, 24, L"Sound",  gSoundEnabled?NEW_APP_COLOR_GOOD:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                    DrawButton(X+220,  CY+210, 100, 24, L"Reset",      COLOR_BTN_CLOSE,    COLOR_TEXT);

                                    DrawString(L"Power", X, CY+244, COLOR_TEXT);
                                    DrawButton(X,      CY+262, 100, 24, L"Shell :>",    NEW_APP_COLOR_GOOD, COLOR_TEXT);
                                    DrawButton(X+110,  CY+262, 100, 24, L"Reboot",   COLOR_TOOLBAR_BG,   COLOR_TEXT);
                                    DrawButton(X+220,  CY+262, 100, 24, L"Shutdown", COLOR_BTN_CLOSE,    COLOR_TEXT);
                                  }
                                }

                                BOOLEAN InputSettings(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last) {
                                  if (!Click || Last) return TRUE;
                                  INT32 X = Win->X + 10, Y = Win->Y + 36, CY = Y + 40;
                                  if (IsInRect(MX,MY,X,Y,130,24)) { gSettingSection = 0; return TRUE; }
                                  if (IsInRect(MX,MY,X+135,Y,100,24)) { gSettingSection = 1; return TRUE; }
                                  if (IsInRect(MX,MY,X+240,Y,120,24)) { gSettingSection = 2; return TRUE; }
                                  if (gSettingSection == 0) {
                                    if (IsInRect(MX,MY,X,     CY+20, 88,22)) { gWallpaperMode=0;  gWallpaperCacheDirty=TRUE; return TRUE; }
                                    if (IsInRect(MX,MY,X+92,  CY+20, 88,22)) { gWallpaperMode=1;  gWallpaperCacheDirty=TRUE; return TRUE; }
                                    if (IsInRect(MX,MY,X+184, CY+20, 88,22)) { gWallpaperMode=2;  gWallpaperCacheDirty=TRUE; return TRUE; }
                                    if (IsInRect(MX,MY,X+276, CY+20, 88,22)) { gWallpaperMode=3;  gWallpaperCacheDirty=TRUE; return TRUE; }
                                    if (IsInRect(MX,MY,X+368, CY+20, 88,22)) { gWallpaperMode=4;  gWallpaperCacheDirty=TRUE; return TRUE; }
                                    if (IsInRect(MX,MY,X,     CY+44, 88,22)) { gWallpaperMode=5;  gWallpaperCacheDirty=TRUE; gWallpaperAnimate=TRUE; return TRUE; }
                                    if (IsInRect(MX,MY,X+92,  CY+44, 88,22)) { gWallpaperMode=6;  gWallpaperCacheDirty=TRUE; return TRUE; }
                                    if (IsInRect(MX,MY,X+184, CY+44, 88,22)) { gWallpaperMode=7;  gWallpaperCacheDirty=TRUE; return TRUE; }
                                    if (IsInRect(MX,MY,X+276, CY+44, 88,22)) { gWallpaperMode=8;  gWallpaperCacheDirty=TRUE; gWallpaperAnimate=TRUE; return TRUE; }
                                    if (IsInRect(MX,MY,X+368, CY+44, 88,22)) { gWallpaperMode=9;  gWallpaperCacheDirty=TRUE; gWallpaperAnimate=TRUE; return TRUE; }
                                    if (IsInRect(MX,MY,X,     CY+68, 88,22)) { gWallpaperMode=10; gWallpaperCacheDirty=TRUE; gWallpaperAnimate=TRUE; return TRUE; }
                                    for (INT32 i = 0; i < 32; i++) {
                                      INT32 bx = X + (i % 8) * 48;
                                      INT32 by = CY + 118 + (i / 8) * 22;
                                      if (IsInRect(MX,MY,bx,by,44,18)) {
                                        gWallpaperColor1 = gAccentPaletteA[i];
                                        gWallpaperCacheDirty = TRUE;
                                        return TRUE;
                                      }
                                    }
                                    for (INT32 i = 0; i < 32; i++) {
                                      INT32 bx = X + (i % 8) * 48;
                                      INT32 by = CY + 238 + (i / 8) * 22;
                                      if (IsInRect(MX,MY,bx,by,44,18)) {
                                        gWallpaperColor2 = gAccentPaletteB[i];
                                        gWallpaperCacheDirty = TRUE;
                                        return TRUE;
                                      }
                                    }
                                    if (IsInRect(MX,MY,X,     CY+350,130,24)){ gWallpaperAnimate=!gWallpaperAnimate; gWallpaperCacheDirty=TRUE; return TRUE; }
                                  } else if (gSettingSection == 1) {
                                    if (IsInRect(MX,MY,X,     CY+54, 60,24)) { gFontScale=1; return TRUE; }
                                    if (IsInRect(MX,MY,X+64,  CY+54, 60,24)) { gFontScale=2; return TRUE; }
                                    if (IsInRect(MX,MY,X+128, CY+54, 60,24)) { gFontScale=3; return TRUE; }
                                  } else {
                                    if (IsInRect(MX,MY,X,     CY+20, 80,24)) { gSettingClock24h=0; return TRUE; }
                                    if (IsInRect(MX,MY,X+84,  CY+20, 80,24)) { gSettingClock24h=1; return TRUE; }
                                    if (IsInRect(MX,MY,X,     CY+76, 80,24)) { gSettingMouseSpeed=0; return TRUE; }
                                    if (IsInRect(MX,MY,X+84,  CY+76, 80,24)) { gSettingMouseSpeed=1; return TRUE; }
                                    if (IsInRect(MX,MY,X+168, CY+76, 80,24)) { gSettingMouseSpeed=2; return TRUE; }
                                    if (IsInRect(MX,MY,X,     CY+132,88,24)) { ApplyThemePreset(0); return TRUE; }
                                    if (IsInRect(MX,MY,X+92,  CY+132,88,24)) { ApplyThemePreset(1); return TRUE; }
                                    if (IsInRect(MX,MY,X+184, CY+132,88,24)) { ApplyThemePreset(2); return TRUE; }
                                    if (IsInRect(MX,MY,X+276, CY+132,88,24)) { ApplyThemePreset(3); return TRUE; }
                                    if (IsInRect(MX,MY,X+368, CY+132,88,24)) { ApplyThemePreset(4); return TRUE; }
                                    if (IsInRect(MX,MY,X,     CY+210,100,24)) {
                                      gSoundEnabled = !gSoundEnabled;
                                      if (!gSoundEnabled)
                                        PianoStopNote();
                                      return TRUE;
                                    }
                                    if (IsInRect(MX,MY,X+220, CY+210,100,24)) { ResetDefaults(); return TRUE; }
                                    if (IsInRect(MX,MY,X,     CY+262,100,24)) { gInShellMode = TRUE; return TRUE; }
                                    if (IsInRect(MX,MY,X+110, CY+262,100,24)) { ShowShutdownSequence(TRUE);  return TRUE; }
                                    if (IsInRect(MX,MY,X+220, CY+262,100,24)) { ShowShutdownSequence(FALSE); return TRUE; }
                                  }
                                  return TRUE;
                                }

                                STATIC UINT32 G2048Rand(VOID) { g2048Rng = g2048Rng*1664525u + 1013904223u; return g2048Rng; }

                                STATIC VOID G2048Spawn(VOID) {
                                  INT32 empties[16][2], n = 0;
                                  for (INT32 y=0;y<G2048_N;y++) for (INT32 x=0;x<G2048_N;x++)
                                    if (!g2048Board[y][x]) { empties[n][0]=x; empties[n][1]=y; n++; }
                                    if (!n) return;
                                    UINT32 r = G2048Rand() % n;
                                  g2048Board[empties[r][1]][empties[r][0]] = (G2048Rand()%10 < 9) ? 2 : 4;
                                }

                                STATIC VOID G2048Reset(VOID) {
                                  gBS->SetMem(g2048Board, sizeof(g2048Board), 0);
                                  g2048Score = 0; g2048GameOver = FALSE; g2048Won = FALSE;
                                  G2048Spawn(); G2048Spawn();
                                }

                                STATIC BOOLEAN G2048Slide(INT32 *line) {
                                  INT32 out[G2048_N] = {0}, oi = 0, last = -1;
                                  BOOLEAN moved = FALSE;
                                  for (INT32 i=0;i<G2048_N;i++) {
                                    if (!line[i]) continue;
                                    if (last >= 0 && out[last] == line[i]) {
                                      out[last] *= 2; g2048Score += out[last];
                                      if (out[last] == 2048) g2048Won = TRUE;
                                      last = -1; moved = TRUE;
                                    } else { out[oi /* oi ._. */] = line[i]; last = oi; oi++; moved = TRUE; }
                                  }
                                  for (INT32 i=0;i<G2048_N;i++) { if (line[i] != out[i]) moved = TRUE; line[i] = out[i]; }
                                  return moved;
                                }

                                STATIC BOOLEAN G2048Move(INT32 dx, INT32 dy) {
                                  if (g2048GameOver) return FALSE;
                                  BOOLEAN moved = FALSE;
                                  for (INT32 i=0;i<G2048_N;i++) {
                                    INT32 line[G2048_N];
                                    for (INT32 j=0;j<G2048_N;j++) {
                                      INT32 x = dx>0 ? G2048_N-1-j : dx<0 ? j : i;
                                      INT32 y = dy>0 ? G2048_N-1-j : dy<0 ? j : i;
                                      line[j] = (INT32)g2048Board[y][x];
                                    }
                                    if (G2048Slide(line)) moved = TRUE;
                                    for (INT32 j=0;j<G2048_N;j++) {
                                      INT32 x = dx>0 ? G2048_N-1-j : dx<0 ? j : i;
                                      INT32 y = dy>0 ? G2048_N-1-j : dy<0 ? j : i;
                                      g2048Board[y][x] = (UINT32)line[j];
                                    }
                                  }
                                  if (moved) {
                                    G2048Spawn();
                                    BOOLEAN any = FALSE;
                                    for (INT32 y=0;y<G2048_N;y++) for (INT32 x=0;x<G2048_N;x++) if (!g2048Board[y][x]) any = TRUE;
                                    if (!any) {
                                      BOOLEAN canMove = FALSE;
                                      for (INT32 y=0;y<G2048_N;y++) for (INT32 x=0;x<G2048_N;x++) {
                                        if (x+1<G2048_N && g2048Board[y][x]==g2048Board[y][x+1]) canMove = TRUE;
                                        if (y+1<G2048_N && g2048Board[y][x]==g2048Board[y+1][x]) canMove = TRUE;
                                      }
                                      if (!canMove) g2048GameOver = TRUE;
                                    }
                                  }
                                  return moved;
                                }

                                STATIC UINT32 G2048Color(UINT32 v) {
                                  switch (v) {
                                    case 0:    return RGB(30,41,59);
                                    case 2:    return RGB(238,228,218);
                                    case 4:    return RGB(237,224,200);
                                    case 8:    return RGB(242,177,121);
                                    case 16:   return RGB(245,149,99);
                                    case 32:   return RGB(246,124,95);
                                    case 64:   return RGB(246,94,59);
                                    case 128:  return RGB(237,207,114);
                                    case 256:  return RGB(237,204,97);
                                    case 512:  return RGB(237,200,80);
                                    case 1024: return RGB(237,197,63);
                                    case 2048: return RGB(237,194,46);
                                    default:   return RGB(60,60,60);
                                  }
                                }

                                VOID Render2048(UEFI_WINDOW *Win) {
                                  DrawWindowTitleBar(Win);
                                  INT32 X = Win->X + 12, Y = Win->Y + 36;
                                  CHAR16 Buf[64];
                                  UnicodeSPrint(Buf, sizeof(Buf), L"Score: %d  Best: %d", g2048Score, g2048Best);
                                  DrawString(Buf, X, Y, COLOR_TEXT);
                                  INT32 BoardX = X, BoardY = Y + 22;
                                  DrawRect(BoardX-2, BoardY-2, G2048_N*G2048_CELL+4, G2048_N*G2048_CELL+4, COLOR_WIN_BORDER);
                                  for (INT32 y=0;y<G2048_N;y++) for (INT32 x=0;x<G2048_N;x++) {
                                    UINT32 v = g2048Board[y][x];
                                    INT32 px = BoardX + x*G2048_CELL, py = BoardY + y*G2048_CELL;
                                    DrawRect(px+2, py+2, G2048_CELL-4, G2048_CELL-4, G2048Color(v));
                                    if (v) {
                                      CHAR16 NB[8]; UnicodeSPrint(NB, sizeof(NB), L"%d", v);
                                      DrawString(NB, px + G2048_CELL/2 - TextW(NB)/2, py + G2048_CELL/2 - CharH()/2, RGB(30,30,30));
                                    }
                                  }
                                  DrawButton(X, BoardY + G2048_N*G2048_CELL + 10, 90, 26, L"New Game", COLOR_TITLE_ACTIVE, COLOR_TEXT);
                                  if (g2048GameOver) DrawString(L"GAME OVER", X+120, BoardY+G2048_N*G2048_CELL+16, COLOR_BTN_CLOSE);
                                  else if (g2048Won)  DrawString(L"YOU WIN!",  X+120, BoardY+G2048_N*G2048_CELL+16, NEW_APP_COLOR_GOOD);
                                }

                                BOOLEAN Input2048(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last) {
                                  if (!Click || Last) return TRUE;
                                  INT32 X = Win->X + 12, Y = Win->Y + 36;
                                  INT32 BoardY = Y + 22;
                                  if (IsInRect(MX,MY,X,BoardY+G2048_N*G2048_CELL+10,90,26)) G2048Reset();
                                  return TRUE;
                                }

                                STATIC VOID PongResetBall(INT32 dir) {
                                  gPongBallX = PONG_W/2; gPongBallY = PONG_H/2;
                                  gPongBallVX = 5*dir; gPongBallVY = (INT32)((gSnakeTick & 1) ? 4 : -4);
                                  gPongPlayerY = gPongAiY = (PONG_H - PONG_PH)/2;
                                }

                                VOID UpdatePong(VOID) {
                                  if (gPongGameOver) return;

                                  gPongBallX += gPongBallVX;
                                  gPongBallY += gPongBallVY;

                                  if (gPongBallY <= 0) {
                                    gPongBallY = 0;
                                    gPongBallVY = -gPongBallVY;
                                  } else if (gPongBallY >= PONG_H - 6) {
                                    gPongBallY = PONG_H - 6;
                                    gPongBallVY = -gPongBallVY;
                                  }

                                  if (gPongBallVX < 0 &&
                                    gPongBallX <= PONG_PW + 4 &&
                                    gPongBallY + 6 >= gPongPlayerY &&
                                    gPongBallY <= gPongPlayerY + PONG_PH) {
                                    gPongBallX = PONG_PW + 4;
                                  gPongBallVX = -gPongBallVX;
                                    }

                                    if (gPongBallVX > 0 &&
                                      gPongBallX >= PONG_W - PONG_PW - 10 &&
                                      gPongBallY + 6 >= gPongAiY &&
                                      gPongBallY <= gPongAiY + PONG_PH) {
                                      gPongBallX = PONG_W - PONG_PW - 10;
                                    gPongBallVX = -gPongBallVX;
                                      }

                                      if (gPongBallX < 0) {
                                        gPongScoreA++;
                                        PongResetBall(1);
                                      }
                                      if (gPongBallX > PONG_W) {
                                        gPongScoreP++;
                                        PongResetBall(-1);
                                      }
                                      if (gPongScoreP >= 7 || gPongScoreA >= 7) {
                                        gPongGameOver = TRUE;
                                      }

                                      /* Predict the ball's height when it reaches the CPU paddle. */
                                      INT32 TargetY = (PONG_H - PONG_PH) / 2;
                                      if (gPongBallVX > 0) {
                                        INT32 PaddleX = PONG_W - PONG_PW - 10;
                                        INT32 Distance = PaddleX - gPongBallX;
                                        INT32 Frames = Distance > 0 ? Distance / gPongBallVX : 0;
                                        INT32 MaxBallY = PONG_H - 6;
                                        INT32 BounceSpan = MaxBallY * 2;
                                        INT32 PredictedY = gPongBallY + gPongBallVY * Frames;

                                        PredictedY %= BounceSpan;
                                        if (PredictedY < 0) PredictedY += BounceSpan;
                                        if (PredictedY > MaxBallY) {
                                          PredictedY = BounceSpan - PredictedY;
                                        }
                                        TargetY = PredictedY - PONG_PH / 2;
                                      }

                                      if (TargetY < 0) TargetY = 0;
                                      if (TargetY > PONG_H - PONG_PH) {
                                        TargetY = PONG_H - PONG_PH;
                                      }

                                      /* A bounded movement speed keeps the CPU beatable. */
                                      if (gPongAiY < TargetY) {
                                        gPongAiY += 3;
                                        if (gPongAiY > TargetY) gPongAiY = TargetY;
                                      } else if (gPongAiY > TargetY) {
                                        gPongAiY -= 3;
                                        if (gPongAiY < TargetY) gPongAiY = TargetY;
                                      }
                                }

                                VOID RenderPong(UEFI_WINDOW *Win) {
                                  DrawWindowTitleBar(Win);
                                  INT32 X = Win->X + 12, Y = Win->Y + 36;
                                  CHAR16 Buf[64];
                                  UnicodeSPrint(Buf, sizeof(Buf), L"  YOU  %d     -     %d  CPU  ", gPongScoreP, gPongScoreA);
                                  DrawString(Buf, X + 100, Y, gPongGameOver ? COLOR_BTN_CLOSE : NEW_APP_COLOR_ACCENT);
                                  INT32 FX = X, FY = Y + 20;
                                  DrawRect(FX-2, FY-2, PONG_W+4, PONG_H+4, COLOR_WIN_BORDER);
                                  DrawRect(FX, FY, PONG_W, PONG_H, RGB(10,15,25));
                                  DrawRect(FX+PONG_W/2-1, FY, 2, PONG_H, RGB(60,70,90));
                                  DrawRect(FX+4, FY+gPongPlayerY, PONG_PW, PONG_PH, NEW_APP_COLOR_GOOD);
                                  DrawRect(FX+PONG_W-PONG_PW-4, FY+gPongAiY, PONG_PW, PONG_PH, COLOR_BTN_CLOSE);
                                  DrawRect(FX+gPongBallX, FY+gPongBallY, 6, 6, RGB(255,255,255));
                                  DrawButton(X, FY+PONG_H+8, 90, 24, L"New Game", COLOR_TITLE_ACTIVE, COLOR_TEXT);
                                  if (gPongGameOver) DrawString(L"MATCH OVER", X+120, FY+PONG_H+14, COLOR_BTN_CLOSE);
                                }

                                BOOLEAN InputPong(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last) {
                                  if (!Click || Last) return TRUE;
                                  INT32 X = Win->X + 12, FY = Win->Y + 36 + 20;
                                  if (IsInRect(MX,MY,X,FY+PONG_H+8,90,24)) {
                                    gPongScoreP = gPongScoreA = 0; gPongGameOver = FALSE; PongResetBall(1);
                                  }
                                  return TRUE;
                                }

                                VOID RenderHexViewer(UEFI_WINDOW *Win) {
                                  DrawWindowTitleBar(Win);
                                  INT32 X = Win->X + 10, Y = Win->Y + 36;
                                  DrawButton(X, Y, 90, 24, L"Open File", COLOR_TITLE_ACTIVE, COLOR_TEXT);
                                  DrawButton(X+95, Y, 60, 24, L"Up",   COLOR_TOOLBAR_BG, COLOR_TEXT);
                                  DrawButton(X+160, Y, 60, 24, L"Down", COLOR_TOOLBAR_BG, COLOR_TEXT);
                                  DrawString(gHexFileName, X+230, Y+8, COLOR_TEXT);
                                  INT32 DY = Y + 34;
                                  DrawRect(X, DY, Win->W-20, Win->H-80, COLOR_CANVAS);
                                  UINTN rows = gHexLen / HEX_BYTES_PER_ROW + (gHexLen % HEX_BYTES_PER_ROW ? 1 : 0);
                                  INT32 maxRows = (Win->H - 80) / (CharH()+2);
                                  for (INT32 r = 0; r < maxRows && (UINTN)(r + gHexScroll) < rows; r++) {
                                    UINTN off = (gHexScroll + r) * HEX_BYTES_PER_ROW;
                                    CHAR16 Line[128], Tmp[16];
                                    UnicodeSPrint(Line, sizeof(Line), L"%04x  ", (UINT32)off);
                                    for (INT32 i = 0; i < HEX_BYTES_PER_ROW; i++) {
                                      UINTN p = off + i;
                                      if (p < gHexLen) UnicodeSPrint(Tmp, sizeof(Tmp), L"%02x ", gHexData[p]);
                                      else             UnicodeSPrint(Tmp, sizeof(Tmp), L"   ");
                                      StrCatS(Line, 128, Tmp);
                                    }
                                    StrCatS(Line, 128, L" ");
                                    for (INT32 i = 0; i < HEX_BYTES_PER_ROW; i++) {
                                      UINTN p = off + i;
                                      CHAR16 ch[2] = { (p<gHexLen && gHexData[p]>=32 && gHexData[p]<127) ? gHexData[p] : L'.', 0 };
                                      StrCatS(Line, 128, ch);
                                    }
                                    DrawString(Line, X+6, DY+4 + r*(CharH()+2), COLOR_TEXT);
                                  }
                                }

                                BOOLEAN InputHexViewer(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last) {
                                  if (!Click || Last) return TRUE;
                                  INT32 X = Win->X + 10, Y = Win->Y + 36;
                                  if (IsInRect(MX,MY,X,Y,90,24)) {
                                    FileDialogOpen(FILEDLG_OPEN, FD_P_HEX_LOAD);
                                    return TRUE;
                                  }
                                  if (IsInRect(MX,MY,X+95,Y,60,24) && gHexScroll>0) { gHexScroll--; return TRUE; }
                                  if (IsInRect(MX,MY,X+160,Y,60,24)) {
                                    UINTN rows = gHexLen / HEX_BYTES_PER_ROW + (gHexLen % HEX_BYTES_PER_ROW ? 1 : 0);
                                    if (gHexScroll + 1 < rows) gHexScroll++;
                                    return TRUE;
                                  }
                                  return TRUE;
                                }

                                STATIC VOID MSReset(VOID) {
                                  gBS->SetMem(gMSBoard, sizeof(gMSBoard), 0);
                                  gBS->SetMem(gMSState, sizeof(gMSState), 0);
                                  gMSGameOver = gMSWon = FALSE;
                                  gMSFirstClick = TRUE;
                                }

                                STATIC VOID MSPlaceMines(INT32 sx, INT32 sy) {
                                  INT32 placed = 0;
                                  while (placed < MS_MINES) {
                                    gMSRng = gMSRng*1664525u + 1013904223u;
                                    INT32 x = gMSRng % MS_W;
                                    gMSRng = gMSRng*1664525u + 1013904223u;
                                    INT32 y = gMSRng % MS_H;
                                    if (gMSBoard[y][x] == 9) continue;
                                    if (x == sx && y == sy) continue;
                                    gMSBoard[y][x] = 9; placed++;
                                  }
                                  for (INT32 y=0;y<MS_H;y++) for (INT32 x=0;x<MS_W;x++) {
                                    if (gMSBoard[y][x] == 9) continue;
                                    UINT8 n = 0;
                                    for (INT32 dy=-1;dy<=1;dy++) for (INT32 dx=-1;dx<=1;dx++) {
                                      INT32 nx=x+dx, ny=y+dy;
                                      if (nx>=0&&nx<MS_W&&ny>=0&&ny<MS_H && gMSBoard[ny][nx]==9) n++;
                                    }
                                    gMSBoard[y][x] = n;
                                  }
                                }

                                STATIC VOID MSReveal(INT32 x, INT32 y) {
                                  if (x<0||x>=MS_W||y<0||y>=MS_H) return;
                                  if (gMSState[y][x]) return;
                                  gMSState[y][x] = 1;
                                  if (gMSBoard[y][x] == 9) { gMSGameOver = TRUE; return; }
                                  if (gMSBoard[y][x] == 0)
                                    for (INT32 dy=-1;dy<=1;dy++) for (INT32 dx=-1;dx<=1;dx++)
                                      if (dx||dy) MSReveal(x+dx, y+dy);
                                }

                                STATIC BOOLEAN MSIsWon(VOID) {
                                  for (INT32 y=0;y<MS_H;y++) for (INT32 x=0;x<MS_W;x++)
                                    if (gMSBoard[y][x]!=9 && !gMSState[y][x]) return FALSE;
                                    return TRUE;
                                }

                                VOID RenderMinesweeper(UEFI_WINDOW *Win) {
                                  DrawWindowTitleBar(Win);
                                  INT32 X = Win->X + 10, Y = Win->Y + 36;
                                  INT32 BoardX = X, BoardY = Y + 34;
                                  for (INT32 y=0;y<MS_H;y++) for (INT32 x=0;x<MS_W;x++) {
                                    INT32 px = BoardX + x*MS_CELL, py = BoardY + y*MS_CELL;
                                    UINT32 bg;
                                    if (gMSState[y][x] == 1) bg = RGB(200,200,200);
                                    else if (gMSState[y][x] == 2) bg = RGB(200,150,40);
                                    else bg = RGB(80,90,120);
                                    DrawRect(px, py, MS_CELL-2, MS_CELL-2, bg);
                                    if (gMSState[y][x] == 1) {
                                      if (gMSBoard[y][x] == 9) {
                                        DrawRect(px+6, py+6, MS_CELL-14, MS_CELL-14, RGB(220,40,40));
                                      } else if (gMSBoard[y][x]) {
                                        CHAR16 NB[4]; UnicodeSPrint(NB, sizeof(NB), L"%d", gMSBoard[y][x]);
                                        DrawString(NB, px+8, py+7, RGB(20,20,20));
                                      }
                                    }
                                  }
                                  DrawButton(X, BoardY + MS_H*MS_CELL + 8, 90, 26, L"New Game", COLOR_TITLE_ACTIVE, COLOR_TEXT);
                                  if (gMSGameOver) DrawString(L"BOOM!", X+110, BoardY+MS_H*MS_CELL+16, COLOR_BTN_CLOSE);
                                  else if (gMSWon)  DrawString(L"CLEARED!", X+110, BoardY+MS_H*MS_CELL+16, NEW_APP_COLOR_GOOD);
                                }

                                BOOLEAN InputMinesweeper(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last) {
                                  if (!Click || Last) return TRUE;
                                  INT32 X = Win->X + 10, Y = Win->Y + 36;
                                  INT32 BoardX = X, BoardY = Y + 34;
                                  if (IsInRect(MX,MY,X,BoardY + MS_H*MS_CELL + 8,90,26)) { MSReset(); return TRUE; }
                                  for (INT32 y=0;y<MS_H;y++) for (INT32 x=0;x<MS_W;x++) {
                                    INT32 px = BoardX + x*MS_CELL, py = BoardY + y*MS_CELL;
                                    if (!IsInRect(MX,MY,px,py,MS_CELL-2,MS_CELL-2)) continue;
                                    if (gMSGameOver || gMSWon) return TRUE;
                                    if (gMSFirstClick) { MSPlaceMines(x,y); gMSFirstClick = FALSE; }
                                    MSReveal(x,y);
                                    if (!gMSGameOver && MSIsWon()) gMSWon = TRUE;
                                    return TRUE;
                                  }
                                  return TRUE;
                                }

                                STATIC UINT32 CPValueFromX(INT32 X, INT32 BarX, INT32 BarW) {
                                  INT32 v = (X - BarX) * 255 / BarW;
                                  if (v < 0) v = 0;
                                  if (v > 255) v = 255;
                                  return (UINT32)v;
                                }

                                VOID RenderColorPicker(UEFI_WINDOW *Win) {
                                  DrawWindowTitleBar(Win);
                                  INT32 X = Win->X + 12, Y = Win->Y + 40;
                                  INT32 BarW = 260, BarH = 20;
                                  DrawString(L"R", X, Y, COLOR_TEXT);
                                  DrawRect(X+20, Y, BarW, BarH, RGB(60,60,60));
                                  DrawRect(X+20, Y, (INT32)(gCP_R * BarW / 255), BarH, RGB(220,60,60));
                                  DrawRect(X+20+(INT32)(gCP_R * BarW / 255)-2, Y-2, 4, BarH+4, RGB(255,255,255));
                                  DrawString(L"G", X, Y+30, COLOR_TEXT);
                                  DrawRect(X+20, Y+30, BarW, BarH, RGB(60,60,60));
                                  DrawRect(X+20, Y+30, (INT32)(gCP_G * BarW / 255), BarH, RGB(60,220,60));
                                  DrawRect(X+20+(INT32)(gCP_G * BarW / 255)-2, Y+28, 4, BarH+4, RGB(255,255,255));
                                  DrawString(L"B", X, Y+60, COLOR_TEXT);
                                  DrawRect(X+20, Y+60, BarW, BarH, RGB(60,60,60));
                                  DrawRect(X+20, Y+60, (INT32)(gCP_B * BarW / 255), BarH, RGB(60,60,220));
                                  DrawRect(X+20+(INT32)(gCP_B * BarW / 255)-2, Y+58, 4, BarH+4, RGB(255,255,255));
                                  UINT32 C = RGB(gCP_R, gCP_G, gCP_B);
                                  DrawRect(X-2, Y+98, 124, 94, RGB(200,200,200));
                                  DrawRect(X, Y+100, 120, 90, C);
                                  UnicodeSPrint(gCP_HexBuf, sizeof(gCP_HexBuf), L"#%02x%02x%02x", gCP_R, gCP_G, gCP_B);
                                  DrawString(gCP_HexBuf, X+140, Y+120, COLOR_TEXT);
                                  DrawButton(X+140, Y+150, 130, 26, L"Set Wallpaper A", COLOR_TITLE_ACTIVE, COLOR_TEXT);
                                  DrawButton(X+140, Y+180, 130, 26, L"Set Wallpaper B", COLOR_TOOLBAR_BG, COLOR_TEXT);
                                }

                                BOOLEAN InputColorPicker(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last) {
                                  INT32 X = Win->X + 12, Y = Win->Y + 40;
                                  INT32 BarW = 260, BarH = 20;
                                  if (Click) {
                                    if      (IsInRect(MX,MY,X+20,Y,BarW,BarH))       gCP_ActiveSlider = 0;
                                    else if (IsInRect(MX,MY,X+20,Y+30,BarW,BarH))    gCP_ActiveSlider = 1;
                                    else if (IsInRect(MX,MY,X+20,Y+60,BarW,BarH))    gCP_ActiveSlider = 2;
                                    else if (!Last) gCP_ActiveSlider = -1;
                                    if (gCP_ActiveSlider == 0) gCP_R = CPValueFromX(MX, X+20, BarW);
                                    if (gCP_ActiveSlider == 1) gCP_G = CPValueFromX(MX, X+20, BarW);
                                    if (gCP_ActiveSlider == 2) gCP_B = CPValueFromX(MX, X+20, BarW);
                                    if (!Last) {
                                      if (IsInRect(MX,MY,X+140,Y+150,130,26)) { gWallpaperColor1 = RGB(gCP_R,gCP_G,gCP_B); gWallpaperCacheDirty=TRUE; }
                                      if (IsInRect(MX,MY,X+140,Y+180,130,26)) { gWallpaperColor2 = RGB(gCP_R,gCP_G,gCP_B); gWallpaperCacheDirty=TRUE; }
                                    }
                                  } else {
                                    gCP_ActiveSlider = -1;
                                  }
                                  return TRUE;
                                }

                                /* ============================================================
                                 * HASH TOOL - MD5 / SHA-1
                                 * ============================================================ */
                                STATIC UINT32 HashRotl32(UINT32 x, UINT32 c) {
                                  return (x << c) | (x >> (32 - c));
                                }

                                STATIC VOID HexEncode(CONST UINT8 *bytes, UINTN len, CHAR16 *out) {
                                  STATIC CONST CHAR16 H[] = L"0123456789abcdef";
                                  for (UINTN i = 0; i < len; i++) {
                                    out[i*2]     = H[(bytes[i] >> 4) & 0xF];
                                    out[i*2 + 1] = H[bytes[i] & 0xF];
                                  }
                                  out[len*2] = L'\0';
                                }

                                STATIC VOID HashInputToBytes(UINT8 *dst, UINTN *dstLen) {
                                  *dstLen = gHashInputLen;
                                  for (UINTN i = 0; i < gHashInputLen; i++) dst[i] = (UINT8)(gHashInput[i] & 0xFF);
                                }

                                STATIC VOID MD5Compute(CONST UINT8 *data, UINTN len, UINT8 out[16]) {
                                  STATIC CONST UINT32 S[64] = {
                                    7,12,17,22, 7,12,17,22, 7,12,17,22, 7,12,17,22,
                                    5, 9,14,20, 5, 9,14,20, 5, 9,14,20, 5, 9,14,20,
                                    4,11,16,23, 4,11,16,23, 4,11,16,23, 4,11,16,23,
                                    6,10,15,21, 6,10,15,21, 6,10,15,21, 6,10,15,21
                                  };
                                  STATIC CONST UINT32 K[64] = {
                                    0xd76aa478,0xe8c7b756,0x242070db,0xc1bdceee,
                                    0xf57c0faf,0x4787c62a,0xa8304613,0xfd469501,
                                    0x698098d8,0x8b44f7af,0xffff5bb1,0x895cd7be,
                                    0x6b901122,0xfd987193,0xa679438e,0x49b40821,
                                    0xf61e2562,0xc040b340,0x265e5a51,0xe9b6c7aa,
                                    0xd62f105d,0x02441453,0xd8a1e681,0xe7d3fbc8,
                                    0x21e1cde6,0xc33707d6,0xf4d50d87,0x455a14ed,
                                    0xa9e3e905,0xfcefa3f8,0x676f02d9,0x8d2a4c8a,
                                    0xfffa3942,0x8771f681,0x6d9d6122,0xfde5380c,
                                    0xa4beea44,0x4bdecfa9,0xf6bb4b60,0xbebfbc70,
                                    0x289b7ec6,0xeaa127fa,0xd4ef3085,0x04881d05,
                                    0xd9d4d039,0xe6db99e5,0x1fa27cf8,0xc4ac5665,
                                    0xf4292244,0x432aff97,0xab9423a7,0xfc93a039,
                                    0x655b59c3,0x8f0ccc92,0xffeff47d,0x85845dd1,
                                    0x6fa87e4f,0xfe2ce6e0,0xa3014314,0x4e0811a1,
                                    0xf7537e82,0xbd3af235,0x2ad7d2bb,0xeb86d391
                                  };

                                  UINT32 a0 = 0x67452301, b0 = 0xefcdab89, c0 = 0x98badcfe, d0 = 0x10325476;

                                  UINTN padded = len + 1;
                                  while (padded % 64 != 56) padded++;
                                  padded += 8;

                                  UINT8 *msg = NULL;
                                  if (EFI_ERROR(gBS->AllocatePool(EfiLoaderData, padded, (VOID**)&msg))) return;
                                  gBS->SetMem(msg, padded, 0);
                                  if (len > 0) gBS->CopyMem(msg, (VOID *)data, len);
                                  msg[len] = 0x80;
                                  UINT64 bits = (UINT64)len * 8;
                                  for (INT32 i = 0; i < 8; i++) msg[padded - 8 + i] = (UINT8)(bits >> (8 * i));

                                  for (UINTN off = 0; off < padded; off += 64) {
                                    UINT32 M[16];
                                    for (INT32 i = 0; i < 16; i++)
                                      M[i] = (UINT32)msg[off + i*4] |
                                      ((UINT32)msg[off + i*4 + 1] <<  8) |
                                      ((UINT32)msg[off + i*4 + 2] << 16) |
                                      ((UINT32)msg[off + i*4 + 3] << 24);

                                    UINT32 A = a0, B = b0, C = c0, D = d0;
                                    for (INT32 i = 0; i < 64; i++) {
                                      UINT32 F; INT32 g;
                                      if (i < 16)      { F = (B & C) | (~B & D);   g = i; }
                                      else if (i < 32) { F = (D & B) | (~D & C);   g = (5*i + 1) % 16; }
                                      else if (i < 48) { F = B ^ C ^ D;            g = (3*i + 5) % 16; }
                                      else             { F = C ^ (B | ~D);         g = (7*i) % 16; }
                                      F = F + A + K[i] + M[g];
                                      A = D; D = C; C = B;
                                      B = B + HashRotl32(F, S[i]);
                                    }
                                    a0 += A; b0 += B; c0 += C; d0 += D;
                                  }

                                  gBS->FreePool(msg);
                                  for (INT32 i = 0; i < 4; i++) out[i]      = (UINT8)(a0 >> (i*8));
                                  for (INT32 i = 0; i < 4; i++) out[4 + i]  = (UINT8)(b0 >> (i*8));
                                  for (INT32 i = 0; i < 4; i++) out[8 + i]  = (UINT8)(c0 >> (i*8));
                                  for (INT32 i = 0; i < 4; i++) out[12 + i] = (UINT8)(d0 >> (i*8));
                                }

                                STATIC VOID SHA1Compute(CONST UINT8 *data, UINTN len, UINT8 out[20]) {
                                  UINT32 h0 = 0x67452301;
                                  UINT32 h1 = 0xEFCDAB89;
                                  UINT32 h2 = 0x98BADCFE;
                                  UINT32 h3 = 0x10325476;
                                  UINT32 h4 = 0xC3D2E1F0;

                                  UINTN padded = len + 1;
                                  while (padded % 64 != 56) padded++;
                                  padded += 8;

                                  UINT8 *msg = NULL;
                                  if (EFI_ERROR(gBS->AllocatePool(EfiLoaderData, padded, (VOID**)&msg))) return;
                                  gBS->SetMem(msg, padded, 0);
                                  if (len > 0) gBS->CopyMem(msg, (VOID *)data, len);
                                  msg[len] = 0x80;
                                  UINT64 bits = (UINT64)len * 8;
                                  for (INT32 i = 0; i < 8; i++) msg[padded - 1 - i] = (UINT8)(bits >> (8 * i));

                                  for (UINTN off = 0; off < padded; off += 64) {
                                    UINT32 w[80];
                                    for (INT32 i = 0; i < 16; i++)
                                      w[i] = ((UINT32)msg[off + i*4]     << 24) |
                                      ((UINT32)msg[off + i*4 + 1] << 16) |
                                      ((UINT32)msg[off + i*4 + 2] <<  8) |
                                      ((UINT32)msg[off + i*4 + 3]);
                                    for (INT32 i = 16; i < 80; i++)
                                      w[i] = HashRotl32(w[i-3] ^ w[i-8] ^ w[i-14] ^ w[i-16], 1);

                                    UINT32 a = h0, b = h1, c = h2, d = h3, e = h4;
                                    for (INT32 i = 0; i < 80; i++) {
                                      UINT32 f, k;
                                      if      (i < 20) { f = (b & c) | (~b & d);            k = 0x5A827999; }
                                      else if (i < 40) { f = b ^ c ^ d;                     k = 0x6ED9EBA1; }
                                      else if (i < 60) { f = (b & c) | (b & d) | (c & d);   k = 0x8F1BBCDC; }
                                      else             { f = b ^ c ^ d;                     k = 0xCA62C1D6; }
                                      UINT32 tmp = HashRotl32(a, 5) + f + e + k + w[i];
                                      e = d; d = c; c = HashRotl32(b, 30); b = a; a = tmp;
                                    }
                                    h0 += a; h1 += b; h2 += c; h3 += d; h4 += e;
                                  }

                                  gBS->FreePool(msg);
                                  for (INT32 i = 0; i < 4; i++) out[i]      = (UINT8)(h0 >> (24 - i*8));
                                  for (INT32 i = 0; i < 4; i++) out[4 + i]  = (UINT8)(h1 >> (24 - i*8));
                                  for (INT32 i = 0; i < 4; i++) out[8 + i]  = (UINT8)(h2 >> (24 - i*8));
                                  for (INT32 i = 0; i < 4; i++) out[12 + i] = (UINT8)(h3 >> (24 - i*8));
                                  for (INT32 i = 0; i < 4; i++) out[16 + i] = (UINT8)(h4 >> (24 - i*8));
                                }

                                STATIC VOID HashComputeBoth(VOID) {
                                  UINT8 bytes[HASH_INPUT_MAX];
                                  UINTN n = 0;
                                  HashInputToBytes(bytes, &n);
                                  UINT8 md5[16], sha1[20];
                                  MD5Compute(bytes, n, md5);
                                  SHA1Compute(bytes, n, sha1);
                                  HexEncode(md5, 16, gHashMd5Out);
                                  HexEncode(sha1, 20, gHashSha1Out);
                                }

                                VOID RenderHash(UEFI_WINDOW *Win) {
                                  DrawWindowTitleBar(Win);
                                  INT32 X = Win->X + 10, Y = Win->Y + 36;
                                  DrawString(L"Hash Tool - MD5 / SHA-1", X, Y, COLOR_TEXT);
                                  DrawString(L"Input:", X, Y+22, RGB(148,163,184));
                                  DrawRect(X, Y+40, Win->W-20, 60, COLOR_CANVAS);
                                  DrawString(gHashInput, X+4, Y+44, COLOR_TEXT);
                                  DrawRect(X+4 + (INT32)gHashInputLen * CharW(), Y+42, 1, CharH()+2, COLOR_CURSOR);
                                  DrawButton(X,          Y+110, 110, 24, L"Compute", COLOR_TITLE_ACTIVE, COLOR_TEXT);
                                  DrawButton(X+120,      Y+110, 90,  24, L"Clear",   COLOR_BTN_CLOSE,    COLOR_TEXT);
                                  DrawString(L"MD5:",  X,      Y+150, RGB(148,163,184));
                                  DrawString(gHashMd5Out[0]  ? gHashMd5Out  : L"(press Compute)", X+50, Y+150, gHashMd5Out[0]  ? NEW_APP_COLOR_GOOD : RGB(100,116,139));
                                  DrawString(L"SHA1:", X,      Y+172, RGB(148,163,184));
                                  DrawString(gHashSha1Out[0] ? gHashSha1Out : L"(press Compute)", X+50, Y+172, gHashSha1Out[0] ? NEW_APP_COLOR_GOOD : RGB(100,116,139));
                                  DrawString(L"Type text in input box. Enter = compute.", X, Win->Y+Win->H-24, RGB(100,116,139));
                                }

                                BOOLEAN InputHash(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last) {
                                  if (!Click || Last) return TRUE;
                                  INT32 X = Win->X + 10, Y = Win->Y + 36;
                                  if (IsInRect(MX,MY,X,Y+110,110,24))  { HashComputeBoth(); return TRUE; }
                                  if (IsInRect(MX,MY,X+120,Y+110,90,24)) {
                                    gHashInput[0] = L'\0'; gHashInputLen = 0;
                                    gHashMd5Out[0] = L'\0'; gHashSha1Out[0] = L'\0';
                                    return TRUE;
                                  }
                                  return TRUE;
                                }


                                STATIC CONST CHAR16 gB64Alphabet[] = L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

                                STATIC INT32 B64Value(CHAR16 c) {
                                  for (INT32 i = 0; i < 64; i++) if (gB64Alphabet[i] == c) return i;
                                  return -1;
                                }

                                STATIC VOID B64Encode(VOID) {
                                  gB64OutputLen = 0;
                                  for (UINTN i = 0; i < gB64InputLen; i += 3) {
                                    UINT8 b0 = (UINT8)(gB64Input[i] & 0xFF);
                                    UINT8 b1 = (i+1 < gB64InputLen) ? (UINT8)(gB64Input[i+1] & 0xFF) : 0;
                                    UINT8 b2 = (i+2 < gB64InputLen) ? (UINT8)(gB64Input[i+2] & 0xFF) : 0;
                                    if (gB64OutputLen + 4 > B64_BUF * 2 - 1) break;
                                    gB64Output[gB64OutputLen++] = gB64Alphabet[b0 >> 2];
                                    gB64Output[gB64OutputLen++] = gB64Alphabet[((b0 & 3) << 4) | (b1 >> 4)];
                                    gB64Output[gB64OutputLen++] = (i+1 < gB64InputLen) ? gB64Alphabet[((b1 & 15) << 2) | (b2 >> 6)] : L'=';
                                    gB64Output[gB64OutputLen++] = (i+2 < gB64InputLen) ? gB64Alphabet[b2 & 63] : L'=';
                                  }
                                  gB64Output[gB64OutputLen] = L'\0';
                                }

                                STATIC VOID B64Decode(VOID) {
                                  gB64OutputLen = 0;
                                  INT32 buf[4]; UINTN bi = 0;
                                  for (UINTN i = 0; i < gB64InputLen; i++) {
                                    if (gB64Input[i] == L'=') break;
                                    INT32 v = B64Value(gB64Input[i]);
                                    if (v < 0) continue;
                                    buf[bi++] = v;
                                    if (bi == 4) {
                                      if (gB64OutputLen + 3 > B64_BUF * 2 - 1) break;
                                      gB64Output[gB64OutputLen++] = (CHAR16)((buf[0] << 2) | (buf[1] >> 4));
                                      gB64Output[gB64OutputLen++] = (CHAR16)(((buf[1] & 15) << 4) | (buf[2] >> 2));
                                      gB64Output[gB64OutputLen++] = (CHAR16)(((buf[2] & 3) << 6) | buf[3]);
                                      bi = 0;
                                    }
                                  }
                                  gB64Output[gB64OutputLen] = L'\0';
                                }

                                VOID RenderBase64(UEFI_WINDOW *Win) {
                                  DrawWindowTitleBar(Win);
                                  INT32 X = Win->X + 10, Y = Win->Y + 36;
                                  DrawString(L"Input:", X, Y, COLOR_TEXT);
                                  DrawRect(X, Y+18, Win->W-20, 60, COLOR_CANVAS);
                                  DrawString(gB64Input, X+4, Y+22, COLOR_TEXT);
                                  DrawButton(X,           Y+88, 90, 24, L"Encode",   COLOR_TITLE_ACTIVE, COLOR_TEXT);
                                  DrawButton(X+96,        Y+88, 90, 24, L"Decode",   COLOR_TOOLBAR_BG,   COLOR_TEXT);
                                  DrawButton(X+192,       Y+88, 90, 24, L"Clear",    COLOR_BTN_CLOSE,    COLOR_TEXT);
                                  DrawString(L"Output:", X, Y+124, COLOR_TEXT);
                                  DrawRect(X, Y+142, Win->W-20, 100, COLOR_CANVAS);
                                  DrawString(gB64Output, X+4, Y+146, NEW_APP_COLOR_GOOD);
                                  DrawString(L"Type in input field. Enter = Encode.", X, Win->Y+Win->H-24, RGB(100,116,139));
                                }

                                BOOLEAN InputBase64(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last) {
                                  if (!Click || Last) return TRUE;
                                  INT32 X = Win->X + 10, Y = Win->Y + 36;
                                  if (IsInRect(MX,MY,X,    Y+88,90,24)) { B64Encode(); return TRUE; }
                                  if (IsInRect(MX,MY,X+96, Y+88,90,24)) { B64Decode(); return TRUE; }
                                  if (IsInRect(MX,MY,X+192,Y+88,90,24)) {
                                    gB64Input[0]=L'\0'; gB64InputLen=0;
                                    gB64Output[0]=L'\0'; gB64OutputLen=0;
                                    return TRUE;
                                  }
                                  return TRUE;
                                }

                                STATIC UINT32 PwRand(VOID) { gPwRng = gPwRng*1664525u + 1013904223u; return gPwRng; }

                                STATIC VOID PwGenerate(VOID) {
                                  CONST CHAR16 *upper = L"ABCDEFGHIJKLMNOPQRSTUVWXYZ";
                                  CONST CHAR16 *lower = L"abcdefghijklmnopqrstuvwxyz";
                                  CONST CHAR16 *digits = L"0123456789";
                                  CONST CHAR16 *syms = L"!@#$%^&*()-_=+[]{}";
                                  CHAR16 pool[160]; UINTN poolLen = 0;
                                  if (gPwUseUpper)  for (UINTN i=0;upper[i];i++)  pool[poolLen++]=upper[i];
                                  if (gPwUseLower)  for (UINTN i=0;lower[i];i++)  pool[poolLen++]=lower[i];
                                  if (gPwUseDigits) for (UINTN i=0;digits[i];i++) pool[poolLen++]=digits[i];
                                  if (gPwUseSymbols)for (UINTN i=0;syms[i];i++)   pool[poolLen++]=syms[i];
                                  if (poolLen == 0 || gPwLen == 0) { gPwOutput[0]=L'\0'; return; }
                                  if (gPwLen > 63) gPwLen = 63;
                                  for (UINTN i = 0; i < gPwLen; i++) gPwOutput[i] = pool[PwRand() % poolLen];
                                  gPwOutput[gPwLen] = L'\0';
                                }

                                VOID RenderPasswordGen(UEFI_WINDOW *Win) {
                                  DrawWindowTitleBar(Win);
                                  INT32 X = Win->X + 12, Y = Win->Y + 40;
                                  CHAR16 Buf[64];
                                  UnicodeSPrint(Buf,sizeof(Buf),L"Length: %d", gPwLen);
                                  DrawString(Buf, X, Y, COLOR_TEXT);
                                  DrawButton(X+130, Y-4, 34, 22, L"-", COLOR_WIN_BORDER, COLOR_TEXT);
                                  DrawButton(X+170, Y-4, 34, 22, L"+", COLOR_TITLE_ACTIVE, COLOR_TEXT);
                                  DrawButton(X,      Y+34, 140, 24, L"Upper A-Z", gPwUseUpper?NEW_APP_COLOR_GOOD:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                  DrawButton(X+146,  Y+34, 140, 24, L"Lower a-z", gPwUseLower?NEW_APP_COLOR_GOOD:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                  DrawButton(X,      Y+64, 140, 24, L"Digits 0-9",gPwUseDigits?NEW_APP_COLOR_GOOD:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                  DrawButton(X+146,  Y+64, 140, 24, L"Symbols",   gPwUseSymbols?NEW_APP_COLOR_GOOD:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                  DrawButton(X, Y+108, 130, 26, L"Generate", COLOR_TITLE_ACTIVE, COLOR_TEXT);
                                  DrawButton(X+140, Y+108, 130, 26, L"Clear", COLOR_BTN_CLOSE, COLOR_TEXT);
                                  DrawRect(X, Y+148, Win->W-24, 40, COLOR_CANVAS);
                                  DrawString(gPwOutput, X+6, Y+162, NEW_APP_COLOR_ACCENT);
                                }

                                BOOLEAN InputPasswordGen(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last) {
                                  if (!Click || Last) return TRUE;
                                  INT32 X = Win->X + 12, Y = Win->Y + 40;
                                  if (IsInRect(MX,MY,X+130,Y-4,34,22)) { if (gPwLen > 4) gPwLen -= 2; return TRUE; }
                                  if (IsInRect(MX,MY,X+170,Y-4,34,22)) { if (gPwLen < 63) gPwLen += 2; return TRUE; }
                                  if (IsInRect(MX,MY,X,     Y+34,140,24)) { gPwUseUpper = !gPwUseUpper; return TRUE; }
                                  if (IsInRect(MX,MY,X+146, Y+34,140,24)) { gPwUseLower = !gPwUseLower; return TRUE; }
                                  if (IsInRect(MX,MY,X,     Y+64,140,24)) { gPwUseDigits= !gPwUseDigits; return TRUE; }
                                  if (IsInRect(MX,MY,X+146, Y+64,140,24)) { gPwUseSymbols=!gPwUseSymbols; return TRUE; }
                                  if (IsInRect(MX,MY,X,     Y+108,130,26)) { PwGenerate(); return TRUE; }
                                  if (IsInRect(MX,MY,X+140, Y+108,130,26)) { gPwOutput[0]=L'\0'; return TRUE; }
                                  return TRUE;
                                }

                                VOID PianoStartNote(UINT32 Freq) {
                                  EFI_STATUS Status;
                                  UINT32 Divisor;
                                  UINT8 State;

                                  if (Freq == 0 || !gSoundEnabled) {
                                    PianoStopNote();
                                    return;
                                  }

                                  /* Do not mix PIT beeps into the Bad Apple PCM soundtrack. */
                                  if (gBadAppleAudioContext.Active) {
                                    StopPitSpeaker();
                                    return;
                                  }

                                  StopPitSpeaker();
                                  /* Piano and Scarlet Fire share the PCM-first tone backend. */
                                  Status = HdaStartPcmTone(Freq, HDA_TONE_ASYNC_BUFFER_MS);
                                  if (!EFI_ERROR(Status))
                                    return;

                                  /* Keep legacy PIT output as fallback when HDA is unavailable. */
                                  Divisor = 1193182U / Freq;
                                  io_outb(0x43, 0xB6);
                                  io_outb(0x42, (UINT8)(Divisor & 0xFFU));
                                  io_outb(0x42, (UINT8)((Divisor >> 8) & 0xFFU));
                                  State = io_inb(0x61);
                                  if ((State & 0x03U) != 0x03U)
                                    io_outb(0x61, State | 0x03U);
                                }

                                VOID PianoStopNote(VOID) {
                                  /* Stop PCM if the note used HDA, and always silence PIT too. */
                                  (VOID)HdaStopPcmTone();
                                  StopPitSpeaker();
                                }

                                /* Async Scarlet Fire player ? never blocks */

                                VOID ScarletFireStart(VOID) {
                                  gScarletIdx = 0;
                                  gScarletNoteEndTsc = 0;
                                  gScarletPlaying = TRUE;
                                }

                                VOID ScarletFireStop(VOID) {
                                  gScarletPlaying = FALSE;
                                  PianoStopNote();
                                }

                                VOID UpdateScarletFire(VOID) {
                                  if (!gScarletPlaying) return;
                                  UINTN count = sizeof(gScarletFire) / sizeof(gScarletFire[0]);
                                  UINT64 now = read_tsc();
                                  if (gScarletNoteEndTsc != 0 && now < gScarletNoteEndTsc) return;
                                  while (gScarletIdx < count) {
                                    MUSIC_NOTE n = gScarletFire[gScarletIdx++];
                                    if (n.Frequency == 0) continue;
                                    PianoStartNote(n.Frequency);
                                    gScarletNoteEndTsc = now + (UINT64)n.Duration * 1000ULL * gTscPerUs;
                                    return;
                                  }
                                  gScarletPlaying = FALSE;
                                  PianoStopNote();
                                }

                                VOID UpdatePianoTick(VOID) {
                                  if (gPianoToneFrames > 0) {
                                    if (gPianoToneFrames == 1) PianoStopNote();
                                    gPianoToneFrames--;
                                  }
                                }

                                STATIC CONST UINT32 gPianoBaseFreqs[12] = {
                                  262, 277, 294, 311, 330, 349, 370, 392, 415, 440, 466, 494
                                };

                                STATIC VOID PianoPlayKey(INT32 idx) {
                                  if (idx < 0 || idx >= 12) return;
                                  UINT32 f = gPianoBaseFreqs[idx];
                                  if (gPianoOctave == 5) f *= 2;
                                  else if (gPianoOctave == 3) f /= 2;
                                  PianoStartNote(f);
                                  gPianoToneFreq = f;
                                  gPianoToneFrames = 25;
                                  gPianoLastKey = idx;
                                }

                                VOID RenderPiano(UEFI_WINDOW *Win) {
                                  DrawWindowTitleBar(Win);
                                  INT32 X = Win->X + 12, Y = Win->Y + 40;
                                  CHAR16 Buf[32];
                                  UnicodeSPrint(Buf,sizeof(Buf),L"Octave: %d", gPianoOctave);
                                  DrawString(Buf, X, Y, COLOR_TEXT);
                                  DrawButton(X+140, Y-4, 60, 22, L"Oct -", COLOR_WIN_BORDER, COLOR_TEXT);
                                  DrawButton(X+206, Y-4, 60, 22, L"Oct +", COLOR_TITLE_ACTIVE, COLOR_TEXT);
                                  CONST CHAR16 *WhiteKeys[] = { L"A", L"S", L"D", L"F", L"G", L"H", L"J" };
                                  CONST INT32   WhiteIdx[]  = { 0, 2, 4, 5, 7, 9, 11 };
                                  INT32 KW = 80, KH = 160, Ky = Y + 40;
                                  for (INT32 i = 0; i < 7; i++) {
                                    UINT32 bg = (gPianoLastKey == WhiteIdx[i] && gPianoToneFrames > 0) ? RGB(37,99,235) : RGB(240,240,240);
                                    DrawButton(X + i*KW, Ky, KW-2, KH, WhiteKeys[i], bg, RGB(20,20,20));
                                  }
                                  CONST CHAR16 *BlackKeys[] = { L"W", L"E", L"T", L"Y", L"U" };
                                  CONST INT32   BlackIdx[]  = { 1, 3, 6, 8, 10 };
                                  CONST INT32   BlackOff[]  = { 1, 2, 4, 5, 6 };
                                  for (INT32 i = 0; i < 5; i++) {
                                    UINT32 bg = (gPianoLastKey == BlackIdx[i] && gPianoToneFrames > 0) ? RGB(37,99,235) : RGB(20,20,20);
                                    DrawButton(X + BlackOff[i]*KW - 26, Ky, 52, 100, BlackKeys[i], bg, COLOR_TEXT);
                                  }
                                  DrawString(L"Keyboard: A S D F G H J = white, W E T Y U = black",
                                             X, Ky + KH + 12, RGB(148,163,184));
                                  DrawString(L"Each note plays for ~0.4 seconds.",
                                             X, Ky + KH + 28, RGB(100,116,139));
                                }

                                BOOLEAN InputPiano(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last) {
                                  if (!Click || Last) return TRUE;
                                  INT32 X = Win->X + 12, Y = Win->Y + 40;
                                  INT32 KW = 80, KH = 160, Ky = Y + 40;
                                  if (IsInRect(MX,MY,X+140,Y-4,60,22)) { if (gPianoOctave > 1) gPianoOctave--; return TRUE; }
                                  if (IsInRect(MX,MY,X+206,Y-4,60,22)) { if (gPianoOctave < 8) gPianoOctave++; return TRUE; }
                                  CONST INT32 WhiteIdx[] = { 0, 2, 4, 5, 7, 9, 11 };
                                  for (INT32 i = 0; i < 7; i++)
                                    if (IsInRect(MX,MY,X+i*KW,Ky,KW-2,KH)) { PianoPlayKey(WhiteIdx[i]); return TRUE; }
                                    CONST INT32 BlackIdx[] = { 1, 3, 6, 8, 10 };
                                  CONST INT32 BlackOff[] = { 1, 2, 4, 5, 6 };
                                  for (INT32 i = 0; i < 5; i++)
                                    if (IsInRect(MX,MY,X+BlackOff[i]*KW-26,Ky,52,100)) { PianoPlayKey(BlackIdx[i]); return TRUE; }
                                    return TRUE;
                                }

                                STATIC UINT32 SolRand(VOID) { gSolRng = gSolRng*1664525u + 1013904223u; return gSolRng; }

                                STATIC BOOLEAN SolIsRed(SOL_CARD c) { return (c.Suit == 1 || c.Suit == 2); }

                                STATIC BOOLEAN SolCanFound(SOL_CARD c, INT32 f) {
                                  if (gSolFoundCount[f] == 0) return (c.Rank == 1);
                                  SOL_CARD top = gSolFound[f][gSolFoundCount[f]-1];
                                  if (top.Suit != c.Suit) return FALSE;
                                  return (c.Rank == top.Rank + 1);
                                }

                                STATIC BOOLEAN SolCanTab(SOL_CARD c, INT32 t) {
                                  if (gSolTabCount[t] == 0) return (c.Rank == 13);
                                  SOL_CARD top = gSolTab[t][gSolTabCount[t]-1];
                                  if (SolIsRed(top) == SolIsRed(c)) return FALSE;
                                  return (c.Rank == top.Rank - 1);
                                }

                                VOID SolNewGame(VOID) {
                                  SOL_CARD deck[52]; UINTN n = 0;
                                  for (UINT8 s = 0; s < 4; s++)
                                    for (UINT8 r = 1; r <= 13; r++) {
                                      deck[n].Rank = r; deck[n].Suit = s;
                                      deck[n].FaceUp = FALSE; deck[n].Exists = TRUE; n++;
                                    }
                                    for (UINTN i = 51; i > 0; i--) {
                                      UINTN j = SolRand() % (i+1);
                                      SOL_CARD t = deck[i]; deck[i] = deck[j]; deck[j] = t;
                                    }
                                    gBS->SetMem(gSolTab, sizeof(gSolTab), 0);
                                  for (INT32 t = 0; t < 7; t++) gSolTabCount[t] = 0;
                                  gBS->SetMem(gSolFound, sizeof(gSolFound), 0);
                                  for (INT32 f = 0; f < 4; f++) gSolFoundCount[f] = 0;
                                  gBS->SetMem(gSolStock, sizeof(gSolStock), 0);
                                  gBS->SetMem(gSolWaste, sizeof(gSolWaste), 0);
                                  gSolStockCount = 0; gSolWasteCount = 0;
                                  gSolSelPile = -1; gSolSelIdx = -1;
                                  gSolWon = FALSE;
                                  UINTN di = 0;
                                  for (INT32 t = 0; t < 7; t++)
                                    for (INT32 r = 0; r <= t; r++) {
                                      gSolTab[t][gSolTabCount[t]++] = deck[di++];
                                      if (r == t) gSolTab[t][gSolTabCount[t]-1].FaceUp = TRUE;
                                    }
                                    while (di < 52) gSolStock[gSolStockCount++] = deck[di++];
                                }

                                STATIC VOID SolDrawCard(INT32 x, INT32 y, SOL_CARD c, INT32 w, INT32 h) {
                                  if (!c.Exists) return;
                                  if (!c.FaceUp) {
                                    DrawRect(x, y, w, h, RGB(30,60,140));
                                    DrawRect(x+3, y+3, w-6, h-6, RGB(20,40,110));
                                    return;
                                  }
                                  DrawRect(x, y, w, h, RGB(240,240,240));
                                  DrawRect(x, y, w, h, RGB(220,220,220));
                                  DrawRect(x+2, y+2, w-4, h-4, RGB(255,255,255));
                                  CONST CHAR16 *Ranks[] = { L"", L"A", L"2", L"3", L"4", L"5", L"6", L"7", L"8", L"9", L"10", L"J", L"Q", L"K" };
                                  CONST CHAR16 *Suits[] = { L"S", L"H", L"D", L"C" };
                                  UINT32 col = SolIsRed(c) ? RGB(200,20,20) : RGB(20,20,20);
                                  DrawString(Ranks[c.Rank], x+6, y+6, col);
                                  DrawString(Suits[c.Suit], x+w-16, y+h-16, col);
                                }

                                VOID RenderSolitaire(UEFI_WINDOW *Win) {
                                  DrawWindowTitleBar(Win);
                                  INT32 X = Win->X + 10, Y = Win->Y + 36;
                                  DrawButton(X, Y, 80, 22, L"New Game", COLOR_TITLE_ACTIVE, COLOR_TEXT);
                                  INT32 CardW = 80, CardH = 100;
                                  INT32 TopY = Y + 32;
                                  INT32 SX = X, SY = TopY;
                                  if (gSolStockCount > 0) DrawRect(SX, SY, CardW, CardH, RGB(30,60,140));
                                  else DrawRect(SX, SY, CardW, CardH, COLOR_WIN_BORDER);
                                  DrawString(L"Stock", SX+18, SY+42, COLOR_TEXT);
                                  INT32 WX = SX + CardW + 12;
                                  if (gSolWasteCount > 0) SolDrawCard(WX, SY, gSolWaste[gSolWasteCount-1], CardW, CardH);
                                  else DrawRect(WX, SY, CardW, CardH, COLOR_WIN_BORDER);
                                  INT32 FX0 = X + 320;
                                  for (INT32 f = 0; f < 4; f++) {
                                    INT32 fx = FX0 + f * (CardW + 12);
                                    if (gSolFoundCount[f] > 0) SolDrawCard(fx, SY, gSolFound[f][gSolFoundCount[f]-1], CardW, CardH);
                                    else DrawRect(fx, SY, CardW, CardH, COLOR_WIN_BORDER);
                                  }
                                  INT32 TabY = SY + CardH + 30;
                                  for (INT32 t = 0; t < 7; t++) {
                                    INT32 tx = X + t * (CardW + 12);
                                    if (gSolTabCount[t] == 0) { DrawRect(tx, TabY, CardW, CardH, COLOR_WIN_BORDER); continue; }
                                    for (INT32 c = 0; c < gSolTabCount[t]; c++) {
                                      INT32 cy = TabY + c * 20;
                                      SolDrawCard(tx, cy, gSolTab[t][c], CardW, CardH);
                                    }
                                    INT32 lastY = TabY + (gSolTabCount[t]-1) * 20;
                                    if (gSolSelPile == t+1 && gSolSelIdx < gSolTabCount[t])
                                      DrawRect(tx-2, lastY-2, CardW+4, CardH+4, RGB(255,240,0));
                                  }
                                  if (gSolWon) DrawString(L"YOU WIN!", X+340, TopY+120, NEW_APP_COLOR_GOOD);
                                  DrawString(L"Click stock to draw. Click card to select, then click a pile.",
                                             X, Win->Y+Win->H-22, RGB(148,163,184));
                                }

                                BOOLEAN InputSolitaire(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last) {
                                  if (!Click || Last) return TRUE;
                                  INT32 X = Win->X + 10, Y = Win->Y + 36;
                                  if (IsInRect(MX,MY,X,Y,80,22)) { SolNewGame(); return TRUE; }
                                  INT32 CardW = 80, CardH = 100;
                                  INT32 TopY = Y + 32;
                                  INT32 SX = X, SY = TopY, WX = SX + CardW + 12, FX0 = X + 320;
                                  INT32 TabY = SY + CardH + 30;
                                  if (IsInRect(MX,MY,SX,SY,CardW,CardH)) {
                                    if (gSolStockCount > 0) {
                                      gSolWaste[gSolWasteCount++] = gSolStock[--gSolStockCount];
                                      gSolWaste[gSolWasteCount-1].FaceUp = TRUE;
                                    } else {
                                      while (gSolWasteCount > 0) {
                                        gSolStock[gSolStockCount++] = gSolWaste[--gSolWasteCount];
                                        gSolStock[gSolStockCount-1].FaceUp = FALSE;
                                      }
                                    }
                                    gSolSelPile = -1; gSolSelIdx = -1;
                                    return TRUE;
                                  }
                                  if (gSolWasteCount > 0 && IsInRect(MX,MY,WX,SY,CardW,CardH)) {
                                    gSolSelPile = 0; gSolSelIdx = gSolWasteCount-1;
                                    return TRUE;
                                  }
                                  for (INT32 f = 0; f < 4; f++) {
                                    INT32 fx = FX0 + f*(CardW+12);
                                    if (IsInRect(MX,MY,fx,SY,CardW,CardH)) {
                                      if (gSolSelPile == 0) {
                                        SOL_CARD c = gSolWaste[gSolSelIdx];
                                        if (SolCanFound(c, f)) {
                                          gSolFound[f][gSolFoundCount[f]++] = c;
                                          gSolWasteCount--;
                                          gSolSelPile = -1;
                                          INT32 total = 0; for (INT32 k = 0; k < 4; k++) total += gSolFoundCount[k];
                                          if (total == 52) gSolWon = TRUE;
                                        }
                                      } else if (gSolSelPile >= 1 && gSolSelIdx == gSolTabCount[gSolSelPile-1]-1) {
                                        INT32 t = gSolSelPile-1;
                                        SOL_CARD c = gSolTab[t][gSolSelIdx];
                                        if (SolCanFound(c, f)) {
                                          gSolFound[f][gSolFoundCount[f]++] = c;
                                          gSolTabCount[t]--;
                                          if (gSolTabCount[t] > 0 && !gSolTab[t][gSolTabCount[t]-1].FaceUp)
                                            gSolTab[t][gSolTabCount[t]-1].FaceUp = TRUE;
                                          gSolSelPile = -1;
                                        }
                                      }
                                      return TRUE;
                                    }
                                  }
                                  for (INT32 t = 0; t < 7; t++) {
                                    INT32 tx = X + t*(CardW+12);
                                    INT32 count = gSolTabCount[t];
                                    INT32 topY = TabY + (count > 0 ? (count-1)*20 : 0);
                                    if (IsInRect(MX,MY,tx,topY,CardW,CardH)) {
                                      if (gSolSelPile >= 0) {
                                        SOL_CARD moving;
                                        if (gSolSelPile == 0) moving = gSolWaste[gSolSelIdx];
                                        else                  moving = gSolTab[gSolSelPile-1][gSolSelIdx];
                                        if (SolCanTab(moving, t)) {
                                          if (gSolSelPile == 0) {
                                            gSolTab[t][gSolTabCount[t]++] = moving;
                                            gSolWasteCount--;
                                          } else {
                                            INT32 src = gSolSelPile - 1;
                                            INT32 movingCount = gSolTabCount[src] - gSolSelIdx;
                                            for (INT32 k = 0; k < movingCount; k++)
                                              gSolTab[t][gSolTabCount[t]++] = gSolTab[src][gSolSelIdx + k];
                                            gSolTabCount[src] -= movingCount;
                                            if (gSolTabCount[src] > 0 && !gSolTab[src][gSolTabCount[src]-1].FaceUp)
                                              gSolTab[src][gSolTabCount[src]-1].FaceUp = TRUE;
                                          }
                                          gSolSelPile = -1;
                                        }
                                        return TRUE;
                                      }
                                      for (INT32 c = count-1; c >= 0; c--) {
                                        INT32 cy = TabY + c*20;
                                        if (IsInRect(MX,MY,tx,cy,CardW,20)) {
                                          if (gSolTab[t][c].FaceUp) { gSolSelPile = t+1; gSolSelIdx = c; }
                                          return TRUE;
                                        }
                                      }
                                      return TRUE;
                                    }
                                  }
                                  return TRUE;
                                }

                                /* ============================================================
                                 * SOFTWARE STORE
                                 * ============================================================ */
                                VOID RenderStore(UEFI_WINDOW *Win) {
                                  DrawWindowTitleBar(Win);
                                  INT32 X = Win->X + 10, Y = Win->Y + 36;
                                  DrawString(L"Software Store", X, Y, COLOR_TEXT);
                                  DrawString(L"Install / uninstall UEFIText apps.", X, Y+18, RGB(148,163,184));
                                  for (INT32 i = 0; i < gStoreAppCount; i++) {
                                    INT32 RowY = Y + 46 + i * 34;
                                    UINT32 rowBg = (gStoreSelected == i) ? COLOR_TITLE_ACTIVE : COLOR_TOOLBAR_BG;
                                    DrawRect(X, RowY, Win->W-20, 30, rowBg);
                                    DrawString(gStoreNames[i], X + 8, RowY + 10, COLOR_TEXT);
                                    CONST CHAR16 *status = gStoreInstalled[i] ? L"Installed" : L"Available";
                                    DrawString(status, X + 340, RowY + 10, gStoreInstalled[i] ? NEW_APP_COLOR_GOOD : NEW_APP_COLOR_WARN);
                                  }
                                  DrawButton(X, Win->Y+Win->H-40, 100, 26, L"Install",   NEW_APP_COLOR_GOOD, COLOR_TEXT);
                                  DrawButton(X+110, Win->Y+Win->H-40, 100, 26, L"Uninstall", COLOR_BTN_CLOSE, COLOR_TEXT);
                                  DrawString(L"Click a row, then Install/Uninstall.", X+220, Win->Y+Win->H-32, RGB(148,163,184));
                                }

                                BOOLEAN InputStore(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last) {
                                  if (!Click || Last) return TRUE;
                                  INT32 X = Win->X + 10, Y = Win->Y + 36;
                                  for (INT32 i = 0; i < (INT32)gStoreAppCount; i++) {
                                    INT32 RowY = Y + 46 + i * 34;
                                    if (IsInRect(MX, MY, X, RowY, Win->W-20, 30)) { gStoreSelected = i; return TRUE; }
                                  }
                                  if (gStoreSelected >= 0) {
                                    UEFI_WINDOW *Target = gStoreTargets[gStoreSelected];
                                    if (IsInRect(MX, MY, X, Win->Y+Win->H-40, 100, 26)) {
                                      gStoreInstalled[gStoreSelected] = TRUE;
                                      for (UINTN k = 0; k < APP_COUNT; k++) {
                                        if (gAppRegistry[k].Win == Target) { gAppRegistry[k].InMenu = TRUE; break; }
                                      }
                                      Target->IsVisible = TRUE;
                                      Target->IsMinimized = FALSE;
                                      BringToFront(Target);
                                      return TRUE;
                                    }
                                    if (IsInRect(MX, MY, X+110, Win->Y+Win->H-40, 100, 26)) {
                                      gStoreInstalled[gStoreSelected] = FALSE;
                                      for (UINTN k = 0; k < APP_COUNT; k++) {
                                        if (gAppRegistry[k].Win == Target) { gAppRegistry[k].InMenu = FALSE; break; }
                                      }
                                      Target->IsVisible = FALSE;
                                      return TRUE;
                                    }
                                  }
                                  return TRUE;
                                }

                                /* ============================================================
                                 * BROWSER
                                 * ============================================================ */
                                STATIC CONST CHAR16 *gBrowserHomePage[] = {
                                  L"UEFIText Browser v1.0",
                                  L"",
                                  L"Type a URL above and press Enter.",
                                  L"Try: about.uefitext",
                                  L"Try: idkhow",
                                  L"Try: local",
                                  L"Try: google.com (not full copy just worked for uefitext ._.)"
                                };

                                STATIC CONST CHAR16 *gBrowserHashingPage[] = {
                                  L"hashing.com",
                                  L"",
                                  L"Welcome to hashing.com",
                                  L"The UEFIText hash utility hub.",
                                  L"",
                                  L"MD5 and SHA-1, computed from typed text.",
                                  L"Nothing leaves the machine. Ever.",
                                  L"",
                                  L"Press the button below to open the tool."
                                };

                                STATIC CONST CHAR16 *gBrowserAboutPage[] = {
                                  L"about.uefitext",
                                  L"",
                                  L"A tiny browser made of pixels and hope.",
                                  L"No HTML parser. No JS engine. No CSS.",
                                  L"Just CHAR16 strings and vibes.",
                                  L"",
                                  L"(c) 2026 UEFIText"
                                };

                                STATIC CONST CHAR16 *gBrowserLocalPage[] = {
                                  L"local://files",
                                  L"",
                                  L"Listing files on the EFI root...",
                                  L"(Use the File Manager for a real view.)",
                                  L"",
                                  L"Make files with: filemake <name>",
                                  L"Then use 'ls' in the shell to see them."
                                };

                                STATIC CONST CHAR16 *gBrowserIdkhowPage[] = {
                                  L"idkhow",
                                  L"",
                                  L"...",
                                  L"",
                                  L"Wait. You typed the magic word.",
                                  L"",
                                  L"You found a hidden page.",
                                  L"Press the button below to unlock the room."
                                };

                                BOOLEAN InputBrowser(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last) {
                                  if (!Click || Last) return TRUE;
                                  INT32 X = Win->X + 10, Y = Win->Y + 36;
                                  if (IsInRect(MX, MY, X+40, Y, 120, 24)) {
                                    /* Back button - return to home */
                                    gBrowserPage = 0;
                                    return TRUE;
                                  }
                                  if (gBrowserPage == 3 && IsInRect(MX, MY, X, Win->Y+Win->H-40, 140, 26)) {
                                    gEasterEggUnlocked = TRUE;
                                    gEasterEggWin.IsVisible = TRUE;
                                    gEasterEggWin.IsMinimized = FALSE;
                                    BringToFront(&gEasterEggWin);
                                    return TRUE;
                                  }
                                  if (gBrowserPage == 4 && IsInRect(MX, MY, X, Win->Y+Win->H-40, 160, 26)) {
                                    gHashWin.IsVisible = TRUE;
                                    gHashWin.IsMinimized = FALSE;
                                    BringToFront(&gHashWin);
                                    return TRUE;
                                  }
                                  return TRUE;
                                }

                                VOID RenderBrowser(UEFI_WINDOW *Win) {
                                  DrawWindowTitleBar(Win);
                                  INT32 X = Win->X + 10, Y = Win->Y + 36;
                                  DrawButton(X, Y, 34, 24, L"<", COLOR_TOOLBAR_BG, COLOR_TEXT);
                                  DrawRect(X+40, Y, Win->W-60, 24, COLOR_CANVAS);
                                  DrawString(gBrowserUrl, X+48, Y+8, COLOR_TEXT);
                                  DrawRect(X+46 + (INT32)gBrowserUrlLen * CharW(), Y+4, 1, 18, COLOR_CURSOR);
                                  INT32 BodyY = Y + 40;
                                  DrawRect(X, BodyY, Win->W-20, Win->H-96, RGB(245,245,245));
                                  CONST CHAR16 **page = gBrowserHomePage;
                                  INT32 pageLen = (INT32)(sizeof(gBrowserHomePage)/sizeof(gBrowserHomePage[0]));
                                  if (gBrowserPage == 1) { page = gBrowserAboutPage; pageLen = (INT32)(sizeof(gBrowserAboutPage)/sizeof(gBrowserAboutPage[0])); }
                                  else if (gBrowserPage == 2) { page = gBrowserLocalPage; pageLen = (INT32)(sizeof(gBrowserLocalPage)/sizeof(gBrowserLocalPage[0])); }
                                  else if (gBrowserPage == 3) { page = gBrowserIdkhowPage; pageLen = (INT32)(sizeof(gBrowserIdkhowPage)/sizeof(gBrowserIdkhowPage[0])); }
                                  else if (gBrowserPage == 4) { page = gBrowserHashingPage; pageLen = (INT32)(sizeof(gBrowserHashingPage)/sizeof(gBrowserHashingPage[0])); }
                                  for (INT32 i = 0; i < pageLen; i++) {
                                    UINT32 col = (i == 0) ? RGB(20,20,20) : RGB(60,60,60);
                                    DrawString(page[i], X+8, BodyY+8 + i*16, col);
                                  }
                                  if (gBrowserPage == 3) {
                                    DrawButton(X, Win->Y+Win->H-40, 140, 26, L"Open secret room", COLOR_TITLE_ACTIVE, COLOR_TEXT);
                                  }
                                  if (gBrowserPage == 4) {
                                    DrawButton(X, Win->Y+Win->H-40, 160, 26, L"Open Hash Tool", COLOR_TITLE_ACTIVE, COLOR_TEXT);
                                  }
                                  DrawString(L"Type a URL then press Enter.", X+160, Win->Y+Win->H-32, RGB(100,116,139));
                                }

                                /* ============================================================
                                 * OFFICE
                                 * ============================================================ */
                                VOID RenderOffice(UEFI_WINDOW *Win) {
                                  DrawWindowTitleBar(Win);
                                  INT32 X = Win->X + 10, Y = Win->Y + 36;
                                  DrawButton(X,     Y, 100, 24, L"Docs",   gOfficeTab==0?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                  DrawButton(X+110, Y, 100, 24, L"Sheets", gOfficeTab==1?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                  DrawButton(X+220, Y, 100, 24, L"Slides", gOfficeTab==2?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG, COLOR_TEXT);
                                  DrawButton(X+360, Y,  90, 24, L"Save",   COLOR_TITLE_ACTIVE, COLOR_TEXT);
                                  DrawButton(X+460, Y,  90, 24, L"Load",   COLOR_TOOLBAR_BG,   COLOR_TEXT);
                                  INT32 EditorY = Y + 34;
                                  INT32 EditorW = Win->W - 20;
                                  INT32 EditorH = Win->H - 120;

                                  if (gOfficeTab == 0) {
                                    DrawRect(X, EditorY, EditorW, EditorH, RGB(253,246,227));
                                    INT32 CurX = X + 8, CurY = EditorY + 8;
                                    for (UINTN i = 0; i < gOfficeDocLen; i++) {
                                      if (gOfficeDocBuf[i] == L'\n') { CurX = X + 8; CurY += CharH()+4; continue; }
                                      if (CurY + CharH() > EditorY + EditorH - 6) break;
                                      DrawChar(gOfficeDocBuf[i], CurX, CurY, RGB(60,60,60));
                                      CurX += CharW();
                                      if (CurX + CharW() >= X + EditorW - 8) { CurX = X + 8; CurY += CharH()+4; }
                                    }
                                    DrawRect(CurX, CurY, 1, CharH()+1, RGB(60,60,60));
                                    DrawString(L"Docs - plain text", X, Win->Y+Win->H-30, RGB(148,163,184));
                                  } else if (gOfficeTab == 1) {
                                    DrawRect(X, EditorY, EditorW, EditorH, RGB(20,20,20));
                                    INT32 CellW = (EditorW - 40) / 6;
                                    INT32 CellH = 22;
                                    INT32 GridX = X + 40;
                                    INT32 GridY = EditorY + 24;
                                    for (INT32 c = 0; c < 6; c++) {
                                      DrawRect(GridX + c*CellW, EditorY, CellW, 22, RGB(60,60,60));
                                      CHAR16 col[2] = { (CHAR16)(L'A' + c), 0 };
                                      DrawString(col, GridX + c*CellW + CellW/2 - 4, EditorY + 7, RGB(240,240,240));
                                    }
                                    for (INT32 r = 0; r < 8; r++) {
                                      DrawRect(X, GridY + r*CellH, 40, CellH, RGB(60,60,60));
                                      CHAR16 rn[4]; UnicodeSPrint(rn, sizeof(rn), L"%d", r+1);
                                      DrawString(rn, X + 6, GridY + r*CellH + 7, RGB(240,240,240));
                                      for (INT32 c = 0; c < 6; c++) {
                                        UINT32 bg = ((r+c) & 1) ? RGB(40,40,40) : RGB(30,30,30);
                                        DrawRect(GridX + c*CellW, GridY + r*CellH, CellW-1, CellH-1, bg);
                                      }
                                    }
                                    INT32 CurX = GridX + 4, CurY = GridY + 4;
                                    INT32 line = 0;
                                    for (UINTN i = 0; i < gOfficeSheetLen; i++) {
                                      if (gOfficeSheetBuf[i] == L'\n') { line++; CurX = GridX + 4; CurY = GridY + 4 + line*CellH; continue; }
                                      if (line >= 8) break;
                                      DrawChar(gOfficeSheetBuf[i], CurX, CurY, RGB(240,240,240));
                                      CurX += CharW();
                                      if (CurX + CharW() >= X + EditorW - 8) { line++; CurX = GridX + 4; CurY = GridY + 4 + line*CellH; }
                                    }
                                    DrawString(L"Sheets - A1 style grid", X, Win->Y+Win->H-30, RGB(148,163,184));
                                  } else {
                                    INT32 ListW = 140;
                                    DrawRect(X, EditorY, ListW, EditorH, RGB(30,30,30));
                                    DrawRect(X + ListW + 6, EditorY, EditorW - ListW - 6, EditorH, RGB(245,245,245));
                                    DrawString(L"Slides", X + 8, EditorY + 6, RGB(240,240,240));
                                    for (INT32 i = 0; i < 4; i++) {
                                      INT32 sy = EditorY + 26 + i*40;
                                      DrawRect(X + 6, sy, ListW - 12, 32, (i==0) ? RGB(80,80,120) : RGB(50,50,50));
                                      CHAR16 sn[8]; UnicodeSPrint(sn, sizeof(sn), L"Slide %d", i+1);
                                      DrawString(sn, X + 12, sy + 10, RGB(240,240,240));
                                    }
                                    INT32 slideX = X + ListW + 6;
                                    DrawString(L"UEFIText Presentation", slideX + 40, EditorY + 60, RGB(30,30,30));
                                    DrawString(L"Type to add body text below.", slideX + 20, EditorY + 90, RGB(100,100,100));
                                    INT32 CurX = slideX + 20, CurY = EditorY + 120;
                                    for (UINTN i = 0; i < gOfficeSlideLen; i++) {
                                      if (gOfficeSlideBuf[i] == L'\n') { CurX = slideX + 20; CurY += CharH()+4; continue; }
                                      if (CurY + CharH() > EditorY + EditorH - 6) break;
                                      DrawChar(gOfficeSlideBuf[i], CurX, CurY, RGB(60,60,60));
                                      CurX += CharW();
                                    }
                                    DrawRect(CurX, CurY, 1, CharH()+1, RGB(60,60,60));
                                    DrawString(L"Slides - presentation view", X, Win->Y+Win->H-30, RGB(148,163,184));
                                  }
                                }

                                BOOLEAN InputOffice(UEFI_WINDOW *Win, INT32 MX, INT32 MY, BOOLEAN Click, BOOLEAN Last) {
                                  if (!Click || Last) return TRUE;
                                  INT32 X = Win->X + 10, Y = Win->Y + 36;
                                  if (IsInRect(MX,MY,X,     Y, 100, 24)) { gOfficeTab = 0; return TRUE; }
                                  if (IsInRect(MX,MY,X+110, Y, 100, 24)) { gOfficeTab = 1; return TRUE; }
                                  if (IsInRect(MX,MY,X+220, Y, 100, 24)) { gOfficeTab = 2; return TRUE; }
                                  if (IsInRect(MX,MY,X+360, Y,  90, 24)) {
                                    if (gOfficeTab == 0) FileDialogOpen(FILEDLG_SAVE, FD_P_OFFICE_DOC_SAVE);
                                    if (gOfficeTab == 1) FileDialogOpen(FILEDLG_SAVE, FD_P_OFFICE_SHEET_SAVE);
                                    if (gOfficeTab == 2) FileDialogOpen(FILEDLG_SAVE, FD_P_OFFICE_SLIDE_SAVE);
                                    return TRUE;
                                  }
                                  if (IsInRect(MX,MY,X+460, Y,  90, 24)) {
                                    if (gOfficeTab == 0) FileDialogOpen(FILEDLG_OPEN, FD_P_OFFICE_DOC_LOAD);
                                    if (gOfficeTab == 1) FileDialogOpen(FILEDLG_OPEN, FD_P_OFFICE_SHEET_LOAD);
                                    if (gOfficeTab == 2) FileDialogOpen(FILEDLG_OPEN, FD_P_OFFICE_SLIDE_LOAD);
                                    return TRUE;
                                  }
                                  return TRUE;
                                }

                                /* ============================================================
                                 * INPUT / TASKBAR / MAIN LOOP
                                 * ============================================================ */
                                VOID PollMouse(BOOLEAN *OutLeftClick) {
                                  BOOLEAN Clicked=FALSE;
                                  STATIC UINT64 LastAbsX=0,LastAbsY=0;
                                  INT32 SpeedMul = (gSettingMouseSpeed == 0) ? 4 : (gSettingMouseSpeed == 2 ? 16 : 8);
                                  for (UINTN i=0;i<gNumMouseDevices;i++) {
                                    EFI_SIMPLE_POINTER_STATE State;
                                    if (!EFI_ERROR(gMouseDevices[i]->GetState(gMouseDevices[i],&State))) {
                                      INT32 dx=(INT32)State.RelativeMovementX;
                                      INT32 dy=(INT32)State.RelativeMovementY;
                                      if (gMouseDevices[i]->Mode&&gMouseDevices[i]->Mode->ResolutionX>0)
                                        dx=(INT32)((State.RelativeMovementX*SpeedMul)/(INT64)gMouseDevices[i]->Mode->ResolutionX);
                                      if (gMouseDevices[i]->Mode&&gMouseDevices[i]->Mode->ResolutionY>0)
                                        dy=(INT32)((State.RelativeMovementY*SpeedMul)/(INT64)gMouseDevices[i]->Mode->ResolutionY);
                                      gMouseX+=dx; gMouseY+=dy;
                                      if (State.LeftButton) Clicked=TRUE;
                                    }
                                  }
                                  if (gAbsMouse) {
                                    EFI_ABSOLUTE_POINTER_STATE AbsState;
                                    if (!EFI_ERROR(gAbsMouse->GetState(gAbsMouse,&AbsState))) {
                                      if (gAbsMouse->Mode&&gAbsMouse->Mode->AbsoluteMaxX>0) {
                                        if (AbsState.CurrentX!=LastAbsX||AbsState.CurrentY!=LastAbsY||AbsState.ActiveButtons!=0) {
                                          gMouseX=(INT32)((AbsState.CurrentX*gScreenWidth)/gAbsMouse->Mode->AbsoluteMaxX);
                                          gMouseY=(INT32)((AbsState.CurrentY*gScreenHeight)/gAbsMouse->Mode->AbsoluteMaxY);
                                          LastAbsX=AbsState.CurrentX; LastAbsY=AbsState.CurrentY;
                                        }
                                      }
                                      if (AbsState.ActiveButtons&(EFI_ABSPTR_TOUCH_OR_FIRST_BUTTON|EFI_ABSP_TouchActive)) Clicked=TRUE;
                                    }
                                  }
                                  if (gMouseX<0) gMouseX=0;
                                  if (gMouseY<0) gMouseY=0;
                                  if (gMouseX>=(INT32)gScreenWidth) gMouseX=gScreenWidth-1;
                                  if (gMouseY>=(INT32)gScreenHeight) gMouseY=gScreenHeight-1;
                                  if (OutLeftClick) *OutLeftClick=Clicked;
                                }

                                VOID PollKeyboard(VOID) {
                                  EFI_INPUT_KEY Key;
                                  if (gST->ConIn->ReadKeyStroke(gST->ConIn,&Key)!=EFI_SUCCESS) return;
                                  gRedrawWindows = TRUE;

                                  if (!gEasterEggUnlocked) {
                                    BOOLEAN TextAppBusy =
                                    (gNotesWin.IsVisible && IsTopWindow(&gNotesWin)) ||
                                    (gMiniIDEWin.IsVisible && IsTopWindow(&gMiniIDEWin)) ||
                                    (gEditorWin.IsVisible && IsTopWindow(&gEditorWin)) ||
                                    (gTextTermWin.IsVisible && IsTopWindow(&gTextTermWin)) ||
                                    (gB64Win.IsVisible && IsTopWindow(&gB64Win)) ||
                                    (gOfficeWin.IsVisible && IsTopWindow(&gOfficeWin)) ||
                                    (gBrowserWin.IsVisible && IsTopWindow(&gBrowserWin));
                                    if (!TextAppBusy && Key.UnicodeChar >= 0x20 && Key.UnicodeChar <= 0x7E) {
                                      CHAR16 Ch = Key.UnicodeChar;
                                      if (Ch == gEasterSequence[gEasterSequencePos]) {
                                        gEasterSequencePos++;
                                        if (gEasterSequence[gEasterSequencePos] == L'\0') {
                                          gEasterEggUnlocked = TRUE;
                                          gEasterEggWin.IsVisible = TRUE; gEasterEggWin.IsMinimized = FALSE;
                                          BringToFront(&gEasterEggWin);
                                          gEasterSequencePos = 0;
                                        }
                                      } else {
                                        gEasterSequencePos = 0;
                                        if (Ch == gEasterSequence[0]) gEasterSequencePos = 1;
                                      }
                                    }
                                  }

                                  if (gBrowserWin.IsVisible && !gBrowserWin.IsMinimized && IsTopWindow(&gBrowserWin)) {
                                    if (Key.UnicodeChar==0x0D || Key.UnicodeChar==0x0A) {
                                      if (StrCmp(gBrowserUrl, L"idkhow") == 0) gBrowserPage = 3;
                                      else if (StrCmp(gBrowserUrl, L"about.uefitext") == 0) gBrowserPage = 1;
                                      else if (StrCmp(gBrowserUrl, L"local") == 0) gBrowserPage = 2;
                                      else if (StrCmp(gBrowserUrl, L"hashing.com") == 0) gBrowserPage = 4;
                                      else gBrowserPage = 0;
                                      gBrowserUrl[0] = L'\0'; gBrowserUrlLen = 0;
                                    } else if (Key.UnicodeChar==0x08) {
                                      if (gBrowserUrlLen > 0) { gBrowserUrlLen--; gBrowserUrl[gBrowserUrlLen] = L'\0'; }
                                    } else if (Key.UnicodeChar>=0x20 && Key.UnicodeChar<=0x7E && gBrowserUrlLen < BROWSER_URL_MAX-1) {
                                      gBrowserUrl[gBrowserUrlLen++] = Key.UnicodeChar;
                                      gBrowserUrl[gBrowserUrlLen] = L'\0';
                                    }
                                    return;
                                  }

                                  if (gOfficeWin.IsVisible && !gOfficeWin.IsMinimized && IsTopWindow(&gOfficeWin)) {
                                    CHAR16 *buf = gOfficeDocBuf; UINTN *len = &gOfficeDocLen; UINTN cap = OFFICE_DOC_MAX;
                                    if (gOfficeTab == 1) { buf = gOfficeSheetBuf; len = &gOfficeSheetLen; cap = OFFICE_SHEET_MAX; }
                                    else if (gOfficeTab == 2) { buf = gOfficeSlideBuf; len = &gOfficeSlideLen; cap = OFFICE_SLIDE_MAX; }
                                    if (Key.UnicodeChar == 0x08) {
                                      if (*len > 0) { (*len)--; buf[*len] = L'\0'; }
                                    } else if (Key.UnicodeChar == 0x0D || Key.UnicodeChar == 0x0A) {
                                      if (*len < cap-1) { buf[*len] = L'\n'; (*len)++; buf[*len] = L'\0'; }
                                    } else if (Key.UnicodeChar >= 0x20 && Key.UnicodeChar <= 0x7E && *len < cap-1) {
                                      buf[*len] = Key.UnicodeChar; (*len)++; buf[*len] = L'\0';
                                    }
                                    return;
                                  }

                                  if (gB64Win.IsVisible && !gB64Win.IsMinimized && IsTopWindow(&gB64Win)) {
                                    if (Key.UnicodeChar==0x0D || Key.UnicodeChar==0x0A) B64Encode();
                                    else if (Key.UnicodeChar==0x08) { if (gB64InputLen>0) { gB64InputLen--; gB64Input[gB64InputLen]=L'\0'; } }
                                    else if (Key.UnicodeChar>=0x20 && Key.UnicodeChar<=0x7E && gB64InputLen<B64_BUF-1) {
                                      gB64Input[gB64InputLen++]=Key.UnicodeChar; gB64Input[gB64InputLen]=L'\0';
                                    }
                                    return;
                                  }

                                  if (gHashWin.IsVisible && !gHashWin.IsMinimized && IsTopWindow(&gHashWin)) {
                                    if (Key.UnicodeChar == 0x0D || Key.UnicodeChar == 0x0A) HashComputeBoth();
                                    else if (Key.UnicodeChar == 0x08) { if (gHashInputLen > 0) { gHashInputLen--; gHashInput[gHashInputLen] = L'\0'; } }
                                    else if (Key.UnicodeChar >= 0x20 && Key.UnicodeChar <= 0x7E && gHashInputLen < HASH_INPUT_MAX-1) {
                                      gHashInput[gHashInputLen++] = Key.UnicodeChar;
                                      gHashInput[gHashInputLen] = L'\0';
                                    }
                                    return;
                                  }

                                  if (gPianoWin.IsVisible && !gPianoWin.IsMinimized && IsTopWindow(&gPianoWin)) {
                                    STATIC CONST CHAR16 White[] = L"asdfghj";
                                    STATIC CONST INT32  WhiteI[] = {0,2,4,5,7,9,11};
                                    STATIC CONST CHAR16 Black[] = L"wetyu";
                                    STATIC CONST INT32  BlackI[] = {1,3,6,8,10};
                                    if (Key.UnicodeChar) {
                                      for (INT32 i = 0; i < 7; i++)
                                        if (Key.UnicodeChar == White[i] || Key.UnicodeChar == (White[i]-32)) { PianoPlayKey(WhiteI[i]); return; }
                                        for (INT32 i = 0; i < 5; i++)
                                          if (Key.UnicodeChar == Black[i] || Key.UnicodeChar == (Black[i]-32)) { PianoPlayKey(BlackI[i]); return; }
                                    }
                                    return;
                                  }

                                  if (g2048Win.IsVisible && !g2048Win.IsMinimized && IsTopWindow(&g2048Win)) {
                                    if (Key.ScanCode==SCAN_UP)    G2048Move(0,-1);
                                    if (Key.ScanCode==SCAN_DOWN)  G2048Move(0, 1);
                                    if (Key.ScanCode==SCAN_LEFT)  G2048Move(-1,0);
                                    if (Key.ScanCode==SCAN_RIGHT) G2048Move(1, 0);
                                    if (g2048Score > g2048Best) g2048Best = g2048Score;
                                    return;
                                  }

                                  if (gPongWin.IsVisible && !gPongWin.IsMinimized && IsTopWindow(&gPongWin)) {
                                    if (Key.UnicodeChar==L'w' || Key.UnicodeChar==L'W' || Key.ScanCode==SCAN_UP) {
                                      gPongPlayerY -= 14; if (gPongPlayerY<0) gPongPlayerY=0;
                                    }
                                    if (Key.UnicodeChar==L's' || Key.UnicodeChar==L'S' || Key.ScanCode==SCAN_DOWN) {
                                      gPongPlayerY += 14; if (gPongPlayerY>PONG_H-PONG_PH) gPongPlayerY=PONG_H-PONG_PH;
                                    }
                                    return;
                                  }

                                  if (gTetrisWin.IsVisible && !gTetrisWin.IsMinimized && IsTopWindow(&gTetrisWin)) {
                                    if (Key.ScanCode == SCAN_LEFT)  { TetrisMove(-1); return; }
                                    if (Key.ScanCode == SCAN_RIGHT) { TetrisMove(1);  return; }
                                    if (Key.ScanCode == SCAN_UP)    { TetrisRotate(); return; }
                                    if (Key.ScanCode == SCAN_DOWN) {
                                      if (!TetrisCollision(gTetrisX,gTetrisY+1,gTetrisPiece,gTetrisRotation)) gTetrisY++;
                                      return;
                                    }
                                    return;
                                  }

                                  if (gNotesWin.IsVisible && !gNotesWin.IsMinimized && IsTopWindow(&gNotesWin)) {
                                    if (Key.UnicodeChar == 0x08) {
                                      if (gNotesLen > 0) { gNotesLen--; gNotesBuffer[gNotesLen] = L'\0'; gNotesDirty = TRUE; }
                                    } else if (Key.UnicodeChar == 0x0D || Key.UnicodeChar == 0x0A) {
                                      if (gNotesLen < NOTES_MAX_TEXT - 1) { gNotesBuffer[gNotesLen++] = L'\n'; gNotesBuffer[gNotesLen] = L'\0'; gNotesDirty = TRUE; }
                                    } else if (Key.UnicodeChar >= 0x20 && Key.UnicodeChar <= 0x7E && gNotesLen < NOTES_MAX_TEXT - 1) {
                                      gNotesBuffer[gNotesLen++] = Key.UnicodeChar;
                                      gNotesBuffer[gNotesLen] = L'\0';
                                      gNotesDirty = TRUE;
                                    }
                                    return;
                                  }

                                  if (gMiniIDEWin.IsVisible && !gMiniIDEWin.IsMinimized && IsTopWindow(&gMiniIDEWin)) {
                                    if (Key.UnicodeChar == 0x08) {
                                      if (gIDELen > 0) { gIDELen--; gIDEBuffer[gIDELen] = L'\0'; gIDECursor = gIDELen; gIDEDirty = TRUE; }
                                    } else if (Key.UnicodeChar == 0x0D || Key.UnicodeChar == 0x0A) {
                                      if (gIDELen < IDE_MAX_TEXT - 1) { gIDEBuffer[gIDELen++] = L'\n'; gIDEBuffer[gIDELen] = L'\0'; gIDECursor = gIDELen; gIDEDirty = TRUE; }
                                    } else if (Key.UnicodeChar >= 0x20 && Key.UnicodeChar <= 0x7E && gIDELen < IDE_MAX_TEXT - 1) {
                                      gIDEBuffer[gIDELen++] = Key.UnicodeChar;
                                      gIDEBuffer[gIDELen] = L'\0';
                                      gIDECursor = gIDELen;
                                      gIDEDirty = TRUE;
                                    }
                                    return;
                                  }

                                  if (gUnitConverterWin.IsVisible && !gUnitConverterWin.IsMinimized && IsTopWindow(&gUnitConverterWin)) {
                                    if (Key.UnicodeChar == 0x08) {
                                      if (gUnitInputLen > 0) { gUnitInputLen--; gUnitInput[gUnitInputLen] = L'\0'; }
                                    } else if (Key.UnicodeChar >= L'0' && Key.UnicodeChar <= L'9' && gUnitInputLen < 31) {
                                      gUnitInput[gUnitInputLen++] = Key.UnicodeChar;
                                      gUnitInput[gUnitInputLen] = L'\0';
                                    }
                                    return;
                                  }

                                  if (gSearchWin.IsVisible && !gSearchWin.IsMinimized && IsTopWindow(&gSearchWin)) {
                                    if (Key.UnicodeChar == 0x08) {
                                      if (gSearchQueryLen > 0) { gSearchQueryLen--; gSearchQuery[gSearchQueryLen] = L'\0'; gSearchDone = FALSE; }
                                    } else if (Key.UnicodeChar >= 0x20 && Key.UnicodeChar <= 0x7E && gSearchQueryLen < 63) {
                                      gSearchQuery[gSearchQueryLen++] = Key.UnicodeChar;
                                      gSearchQuery[gSearchQueryLen] = L'\0';
                                      gSearchDone = FALSE;
                                    }
                                    return;
                                  }

                                  if (gPaintTypingText) {
                                    if (Key.UnicodeChar==0x0D||Key.UnicodeChar==0x0A) {
                                      for (UINTN i=0;i<gPaintTextLen;i++) {
                                        INT32 px=gPaintTextTargetX+(INT32)i*CharW();
                                        INT32 py=gPaintTextTargetY;
                                        for (INT32 r=0;r<8;r++) {
                                          UINT8 row=FONT_8x8[gPaintTextBuf[i]>127?'?':gPaintTextBuf[i]][r];
                                          for (INT32 c=0;c<8;c++)
                                            if (row&(1<<(7-c))) {
                                              INT32 tx=px+c,ty=py+r;
                                              if (tx>=0&&tx<PAINT_W&&ty>=0&&ty<PAINT_H) gPaintCanvas[ty*PAINT_W+tx]=gCurrentColor;
                                            }
                                        }
                                      }
                                      gPaintTypingText=FALSE; gPaintTextBuf[0]=L'\0'; gPaintTextLen=0;
                                    } else if (Key.UnicodeChar==0x08&&gPaintTextLen>0) {
                                      gPaintTextBuf[--gPaintTextLen]=L'\0';
                                    } else if (Key.UnicodeChar>=0x20&&Key.UnicodeChar<=0x7E&&gPaintTextLen<31) {
                                      gPaintTextBuf[gPaintTextLen++]=Key.UnicodeChar;
                                      gPaintTextBuf[gPaintTextLen]=L'\0';
                                    }
                                    return;
                                  }

                                  if (gInTextTermEditor) {
                                    if (Key.ScanCode==SCAN_ESC) { SaveTextTermFile(); gInTextTermEditor=FALSE; }
                                    else if (Key.UnicodeChar==0x08&&gTextTermLen>0) {
                                      gTextTermBuffer[--gTextTermLen]=L'\0';
                                      StrCpyS(gTextTermStatus,64,L"Editing... [at save time: Unsaved]");
                                    } else if ((Key.UnicodeChar==0x0D||Key.UnicodeChar==0x0A)&&gTextTermLen<MAX_TEXT-1) {
                                      gTextTermBuffer[gTextTermLen++]=L'\n'; gTextTermBuffer[gTextTermLen]=L'\0';
                                      StrCpyS(gTextTermStatus,64,L"Editing... [at save time: Unsaved]");
                                    } else if (Key.UnicodeChar>=0x20&&Key.UnicodeChar<=0x7E&&gTextTermLen<MAX_TEXT-1) {
                                      gTextTermBuffer[gTextTermLen++]=Key.UnicodeChar; gTextTermBuffer[gTextTermLen]=L'\0';
                                      StrCpyS(gTextTermStatus,64,L"Editing... [at save time: Unsaved]");
                                    }
                                    return;
                                  }

                                  if (gGuiMatrixActive &&
                                    !gInShellMode &&
                                    !gInTextTermEditor &&
                                    gTextTermWin.IsVisible &&
                                    !gTextTermWin.IsMinimized &&
                                    IsTopWindow(&gTextTermWin)) {

                                    if (Key.ScanCode == SCAN_ESC ||
                                      Key.UnicodeChar == 0x1B) {
                                      gGuiMatrixActive = FALSE;
                                    TerminalPrint(L"Matrix stopped.");
                                      }

                                      gRedrawWindows = TRUE;
                                      return;
                                    }

                                    if ((gInShellMode ||
                                      (gTextTermWin.IsVisible &&
                                      !gTextTermWin.IsMinimized &&
                                      IsTopWindow(&gTextTermWin))) &&
                                      !gInTextTermEditor) {

                                      if (gInShellMode && gShellHelpActive) {
                                        if (Key.ScanCode == SCAN_ESC) {
                                          gShellHelpActive = FALSE;
                                        } else if (Key.UnicodeChar == L' ') {
                                          if (gHelpScroll + SHELL_HELP_LINES_PER_PAGE < HELP_LINE_COUNT)
                                            gHelpScroll += SHELL_HELP_LINES_PER_PAGE;
                                        } else if (Key.UnicodeChar == 0x08) {
                                          if (gHelpScroll >= SHELL_HELP_LINES_PER_PAGE)
                                            gHelpScroll -= SHELL_HELP_LINES_PER_PAGE;
                                        }

                                        gRedrawWindows = TRUE;
                                        return;
                                      }

                                      if (Key.UnicodeChar==0x0D || Key.UnicodeChar==0x0A) {
                                        if (gInShellMode)
                                          ExecuteShellCommand();
                                        else
                                          ExecuteCommandString(gShellCmdBuf,FALSE);

                                        gShellCmdBuf[0]=L'\0';
                                        gShellCmdLen=0;

                                      } else if (Key.UnicodeChar==0x08 && gShellCmdLen>0) {
                                        gShellCmdBuf[--gShellCmdLen]=L'\0';

                                      } else if (Key.UnicodeChar>=0x20 &&
                                        Key.UnicodeChar<=0x7E &&
                                        gShellCmdLen<127) {
                                        gShellCmdBuf[gShellCmdLen++]=Key.UnicodeChar;
                                      gShellCmdBuf[gShellCmdLen]=L'\0';
                                        }

                                        return;
                                      }

                                      if (gSnakeWin.IsVisible) {
                                        if (Key.ScanCode==SCAN_UP&&gSnakeDirY!=1) {gSnakeDirX=0;gSnakeDirY=-1;}
                                        if (Key.ScanCode==SCAN_DOWN&&gSnakeDirY!=-1) {gSnakeDirX=0;gSnakeDirY=1;}
                                        if (Key.ScanCode==SCAN_LEFT&&gSnakeDirX!=1) {gSnakeDirX=-1;gSnakeDirY=0;}
                                        if (Key.ScanCode==SCAN_RIGHT&&gSnakeDirX!=-1) {gSnakeDirX=1;gSnakeDirY=0;}
                                      }

                                      if (gFindWin.IsVisible) {
                                        CHAR16 *TargetBuf=(gActiveField==0)?gFindBuf:gReplaceBuf;
                                        UINTN *TargetLen=(gActiveField==0)?&gFindLen:&gReplaceLen;
                                        if (Key.UnicodeChar==0x08&&*TargetLen>0) TargetBuf[--(*TargetLen)]=L'\0';
                                        else if (Key.UnicodeChar==0x09) gActiveField=!gActiveField;
                                        else if (Key.UnicodeChar>=0x20&&Key.UnicodeChar<=0x7E&&*TargetLen<31) {
                                          TargetBuf[(*TargetLen)++]=Key.UnicodeChar;
                                          TargetBuf[*TargetLen]=L'\0';
                                        }
                                        return;
                                      }

                                      if (gEditorWin.IsVisible) {
                                        if (Key.UnicodeChar==0x08&&gTextLen>0) gTextBuffer[--gTextLen]=L'\0';
                                        else if (Key.UnicodeChar==0x09) {
                                          for (INT32 k=0;k<4&&gTextLen<MAX_TEXT-1;k++) gTextBuffer[gTextLen++] = L' ';
                                          gTextBuffer[gTextLen]=L'\0';
                                        } else if ((Key.UnicodeChar==0x0D||Key.UnicodeChar==0x0A)&&gTextLen<MAX_TEXT-1) {
                                          gTextBuffer[gTextLen++]=L'\n'; gTextBuffer[gTextLen]=L'\0';
                                        } else if (Key.UnicodeChar>=0x20&&Key.UnicodeChar<=0x7E&&gTextLen<MAX_TEXT-1) {
                                          gTextBuffer[gTextLen++]=Key.UnicodeChar; gTextBuffer[gTextLen]=L'\0';
                                        }
                                      }
                                }

                                VOID RenderTaskbarAndStartMenu(VOID) {
                                  INT32 TaskbarY = (INT32)gScreenHeight - TASKBAR_H;
                                  DrawRect(0,TaskbarY,gScreenWidth,TASKBAR_H,COLOR_TOPBAR_BG);
                                  DrawButton(4,TaskbarY+4,TASKBAR_START_W,TASKBAR_BUTTON_H,L"Start",
                                             gStartMenuOpen?COLOR_TITLE_ACTIVE:COLOR_TOOLBAR_BG,COLOR_TEXT);

                                  INT32 LeftArrowX = TASKBAR_START_W + 8;
                                  INT32 WindowAreaX = LeftArrowX + TASKBAR_SCROLL_W + 4;
                                  INT32 RightArrowX = WindowAreaX + (INT32)GetTaskbarVisibleCount() * TASKBAR_BUTTON_W + 4;
                                  DrawButton(LeftArrowX,TaskbarY+4,TASKBAR_SCROLL_W,TASKBAR_BUTTON_H,L"<",COLOR_TOOLBAR_BG,COLOR_TEXT);
                                  DrawButton(RightArrowX,TaskbarY+4,TASKBAR_SCROLL_W,TASKBAR_BUTTON_H,L">",COLOR_TOOLBAR_BG,COLOR_TEXT);

                                  UINTN VisibleCount = GetTaskbarVisibleCount();
                                  UINTN VisibleDrawn = 0;
                                  UINTN SkipDrawn = 0;
                                  for (UINTN i = 0; i < APP_COUNT; i++) {
                                    APP_REG *R = &gAppRegistry[i];
                                    if (!R->InBar || !R->Win || !R->Win->IsVisible) continue;
                                    if (SkipDrawn < gTaskbarScroll) { SkipDrawn++; continue; }
                                    if (VisibleDrawn >= VisibleCount) break;
                                    INT32 ButtonX = WindowAreaX + (INT32)VisibleDrawn * TASKBAR_BUTTON_W;
                                    BOOLEAN IsActive = !R->Win->IsMinimized && IsTopWindow(R->Win);
                                    DrawButton(ButtonX, TaskbarY+4, TASKBAR_BUTTON_W-4, TASKBAR_BUTTON_H, R->BarName,
                                               IsActive ? COLOR_TITLE_ACTIVE : COLOR_TOOLBAR_BG, COLOR_TEXT);
                                    VisibleDrawn++;
                                  }

                                  INT32 ClockX = (INT32)gScreenWidth - TASKBAR_POWER_W - TASKBAR_CLOCK_W - 8;
                                  {
                                    CHAR16 FpsBuf[32];
                                    UnicodeSPrint(FpsBuf, sizeof(FpsBuf), L"FPS:%u R:%u", gFps, gWallpaperRebuilds);
                                    INT32 FpsX = ClockX;
                                    DrawRect(FpsX, TaskbarY+4, TASKBAR_CLOCK_W, TASKBAR_BUTTON_H, COLOR_TOOLBAR_BG);
                                    DrawString(FpsBuf, FpsX+6, TaskbarY+12,
                                               gFps >= 55 ? NEW_APP_COLOR_GOOD :
                                               (gFps >= 30 ? NEW_APP_COLOR_WARN : COLOR_BTN_CLOSE));
                                  }

                                  DrawButton((INT32)gScreenWidth-TASKBAR_POWER_W-4,TaskbarY+4,TASKBAR_POWER_W,TASKBAR_BUTTON_H,L"Power",COLOR_BTN_CLOSE,COLOR_TEXT);

                                  if (gStartMenuOpen) {
                                    INT32 MenuW = 430, MenuH = 300;
                                    INT32 MenuX = 6, MenuY = TaskbarY - MenuH - 4;
                                    DrawRect(MenuX,MenuY,MenuW,MenuH,COLOR_WIN_BG);
                                    DrawRect(MenuX,MenuY,MenuW,22,COLOR_TITLE_ACTIVE);
                                    DrawString(L"Applications",MenuX+10,MenuY+7,COLOR_TEXT);

                                    INT32 VisibleRows = 12, VisibleCols = 2;

                                    UINTN MenuCount = 0;
                                    for (UINTN i = 0; i < APP_COUNT; i++)
                                      if (gAppRegistry[i].InMenu && gAppRegistry[i].Win) MenuCount++;

                                      UINTN TotalRows = (MenuCount + VisibleCols - 1) / VisibleCols;
                                    UINTN MaxScroll = TotalRows > (UINTN)VisibleRows ? TotalRows - VisibleRows : 0;
                                    if (gStartMenuScroll > MaxScroll) gStartMenuScroll = MaxScroll;

                                    for (UINTN r = 0; r < (UINTN)VisibleRows; r++) {
                                      for (INT32 c = 0; c < VisibleCols; c++) {
                                        UINTN want = (r + gStartMenuScroll) * VisibleCols + c;
                                        UINTN seen = 0;
                                        APP_REG *pick = NULL;
                                        for (UINTN i = 0; i < APP_COUNT; i++) {
                                          if (!gAppRegistry[i].InMenu || !gAppRegistry[i].Win) continue;
                                          if (seen++ == want) { pick = &gAppRegistry[i]; break; }
                                        }
                                        if (!pick) break;
                                        INT32 BX = MenuX + 6 + c * 210;
                                        INT32 BY = MenuY + 26 + (INT32)r * 19;
                                        DrawButton(BX, BY, 198, 18, pick->Win->Title, COLOR_TOOLBAR_BG, COLOR_TEXT);
                                      }
                                    }

                                    DrawButton(MenuX + 6,          MenuY + MenuH - 22, 90, 18, L"Up",
                                               gStartMenuScroll == 0 ? COLOR_WIN_BORDER : COLOR_TITLE_ACTIVE, COLOR_TEXT);
                                    DrawButton(MenuX + MenuW - 96, MenuY + MenuH - 22, 90, 18, L"Down",
                                               gStartMenuScroll >= MaxScroll ? COLOR_WIN_BORDER : COLOR_TITLE_ACTIVE, COLOR_TEXT);
                                  }

                                  if (gShowPowerDialog) {
                                    INT32 DiaW = 320, DiaH = 160;
                                    INT32 DiaX = ((INT32)gScreenWidth - DiaW) / 2;
                                    INT32 DiaY = ((INT32)gScreenHeight - DiaH) / 2;
                                    DrawRect(DiaX,DiaY,DiaW,DiaH,COLOR_WIN_BG);
                                    DrawRect(DiaX,DiaY,DiaW,24,COLOR_TITLE_ACTIVE);
                                    DrawString(L"Power popup",DiaX+10,DiaY+6,COLOR_TEXT);
                                    DrawString(L"Select a power operation:",DiaX+15,DiaY+34,COLOR_TEXT);
                                    DrawButton(DiaX+20,DiaY+55,80,30,L"Poweroff",COLOR_BTN_CLOSE,COLOR_TEXT);
                                    DrawButton(DiaX+120,DiaY+55,80,30,L"Reboot",COLOR_TOOLBAR_BG,COLOR_TEXT);
                                    DrawButton(DiaX+220,DiaY+55,80,30,L"Shell",NEW_APP_COLOR_GOOD,COLOR_TEXT);
                                    DrawButton(DiaX+110,DiaY+105,100,25,L"Cancel",COLOR_WIN_BORDER,COLOR_TEXT);
                                  }
                                }

                                VOID DrawMouseCursor(INT32 x,INT32 y) {
                                  for (INT32 r=0;r<16;r++) for (INT32 c=0;c<16;c++) {
                                    UINT8 pixel=MOUSE_CURSOR_16x16[r][c];
                                    if (pixel==1) FastDrawPixel(x+c,y+r,RGB(0,0,0));
                                    else if (pixel==2) FastDrawPixel(x+c,y+r,RGB(255,255,255));
                                  }
                                }

                                VOID ProcessInput(BOOLEAN Click,BOOLEAN LastClick) {
                                  if (gFileDlgMode != FILEDLG_NONE) return;
                                  if (Click && !LastClick) gRedrawWindows = TRUE;
                                  if (!Click) {
                                    for (UINTN i=0;i<gWindowCount;i++)
                                      if (gWinOrder[i]) gWinOrder[i]->IsDragging=FALSE;
                                  } else {
                                    for (UINTN i=0;i<gWindowCount;i++)
                                      if (gWinOrder[i]&&gWinOrder[i]->IsDragging) {
                                        INT32 nx = gMouseX - gWinOrder[i]->DragOffsetX;
                                        INT32 ny = gMouseY - gWinOrder[i]->DragOffsetY;
                                        if (nx != gWinOrder[i]->X || ny != gWinOrder[i]->Y) gDesktopDirty = TRUE;
                                        gWinOrder[i]->X = nx;
                                        gWinOrder[i]->Y = ny;
                                      }
                                  }

                                  if (Click && LastClick &&
                                    gSandboxWin.IsVisible &&
                                    !gSandboxWin.IsMinimized &&
                                    !gSandboxWin.IsDragging &&
                                    IsTopWindow(&gSandboxWin) &&
                                    gSandboxWin.Input) {
                                    gSandboxWin.Input(
                                      &gSandboxWin, gMouseX, gMouseY, TRUE, TRUE
                                    );
                                  gRedrawWindows = TRUE;
                                    }
                                    if (!Click||LastClick) return;

                                    INT32 TaskbarY = (INT32)gScreenHeight - TASKBAR_H;

                                  if (gShowPowerDialog) {
                                    INT32 DiaW=320,DiaH=160;
                                    INT32 DiaX=((INT32)gScreenWidth-DiaW)/2;
                                    INT32 DiaY=((INT32)gScreenHeight-DiaH)/2;
                                    if (IsInRect(gMouseX,gMouseY,DiaX+20,DiaY+55,80,30)) ShowShutdownSequence(FALSE);
                                    else if (IsInRect(gMouseX,gMouseY,DiaX+120,DiaY+55,80,30)) ShowShutdownSequence(TRUE);
                                    else if (IsInRect(gMouseX,gMouseY,DiaX+220,DiaY+55,80,30)) { gInShellMode=TRUE; gShowPowerDialog=FALSE; gStartMenuOpen=FALSE; }
                                    else if (IsInRect(gMouseX,gMouseY,DiaX+110,DiaY+105,100,25)) gShowPowerDialog=FALSE;
                                    return;
                                  }

                                  if (gStartMenuOpen) {
                                    INT32 MenuW = 430, MenuH = 300;
                                    INT32 MenuX = 6, MenuY = TaskbarY - MenuH - 4;
                                    INT32 VisibleRows = 12, VisibleCols = 2;

                                    UINTN MenuCount = 0;
                                    for (UINTN i = 0; i < APP_COUNT; i++)
                                      if (gAppRegistry[i].InMenu && gAppRegistry[i].Win) MenuCount++;

                                      UINTN TotalRows = (MenuCount + VisibleCols - 1) / VisibleCols;
                                    UINTN MaxScroll = TotalRows > (UINTN)VisibleRows ? TotalRows - VisibleRows : 0;

                                    if (IsInRect(gMouseX,gMouseY,MenuX+6,MenuY+MenuH-22,90,18)) {
                                      if (gStartMenuScroll > 0) gStartMenuScroll--;
                                      return;
                                    }
                                    if (IsInRect(gMouseX,gMouseY,MenuX+MenuW-96,MenuY+MenuH-22,90,18)) {
                                      if (gStartMenuScroll < MaxScroll) gStartMenuScroll++;
                                      return;
                                    }
                                    if (IsInRect(gMouseX,gMouseY,MenuX,MenuY,MenuW,MenuH - 22)) {
                                      for (UINTN r = 0; r < (UINTN)VisibleRows; r++) {
                                        for (INT32 c = 0; c < VisibleCols; c++) {
                                          UINTN want = (r + gStartMenuScroll) * VisibleCols + c;
                                          UINTN seen = 0;
                                          APP_REG *pick = NULL;
                                          for (UINTN i = 0; i < APP_COUNT; i++) {
                                            if (!gAppRegistry[i].InMenu || !gAppRegistry[i].Win) continue;
                                            if (seen++ == want) { pick = &gAppRegistry[i]; break; }
                                          }
                                          if (!pick) break;
                                          INT32 BX = MenuX + 6 + c * 210;
                                          INT32 BY = MenuY + 26 + (INT32)r * 19;
                                          if (IsInRect(gMouseX,gMouseY,BX,BY,198,18)) {
                                            pick->Win->IsVisible = TRUE;
                                            pick->Win->IsMinimized = FALSE;
                                            if (pick->Win == &gSettingsWin) gSettingSection = 0;
                                            BringToFront(pick->Win);
                                            gStartMenuOpen = FALSE;
                                            gDesktopDirty = TRUE;
                                            return;
                                          }
                                        }
                                      }
                                    } else if (!IsInRect(gMouseX,gMouseY,6,TaskbarY+4,60,24)) {
                                      gStartMenuOpen = FALSE;
                                      gDesktopDirty = TRUE;
                                    }
                                  }

                                  if (IsInRect(gMouseX,gMouseY,0,TaskbarY,gScreenWidth,TASKBAR_H)) {
                                    if (IsInRect(gMouseX,gMouseY,4,TaskbarY+4,TASKBAR_START_W,TASKBAR_BUTTON_H)) {
                                      gStartMenuOpen = !gStartMenuOpen;
                                      if (gStartMenuOpen) gStartMenuScroll = 0;
                                      gDesktopDirty = TRUE;
                                      return;
                                    }
                                    INT32 LeftArrowX = TASKBAR_START_W + 8;
                                    INT32 WindowAreaX = LeftArrowX + TASKBAR_SCROLL_W + 4;
                                    if (IsInRect(gMouseX,gMouseY,LeftArrowX,TaskbarY+4,TASKBAR_SCROLL_W,TASKBAR_BUTTON_H)) {
                                      if (gTaskbarScroll > 0) gTaskbarScroll--;
                                      return;
                                    }
                                    UINTN VisibleCount = GetTaskbarVisibleCount();
                                    UINTN VisibleIndex = 0;
                                    UINTN SkipDrawn = 0;
                                    for (UINTN i = 0; i < APP_COUNT; i++) {
                                      APP_REG *R = &gAppRegistry[i];
                                      if (!R->InBar || !R->Win || !R->Win->IsVisible) continue;
                                      if (SkipDrawn < gTaskbarScroll) { SkipDrawn++; continue; }
                                      if (VisibleIndex >= VisibleCount) break;
                                      INT32 ButtonX = WindowAreaX + (INT32)VisibleIndex * TASKBAR_BUTTON_W;
                                      if (IsInRect(gMouseX,gMouseY,ButtonX,TaskbarY+4,TASKBAR_BUTTON_W-4,TASKBAR_BUTTON_H)) {
                                        UEFI_WINDOW *W = R->Win;
                                        if (W->IsMinimized) { W->IsMinimized = FALSE; BringToFront(W); }
                                        else if (IsTopWindow(W)) { W->IsMinimized = TRUE; gDesktopDirty = TRUE; }
                                        else BringToFront(W);
                                        return;
                                      }
                                      VisibleIndex++;
                                    }
                                    INT32 RightArrowX = WindowAreaX + (INT32)VisibleCount * TASKBAR_BUTTON_W + 4;
                                    if (IsInRect(gMouseX,gMouseY,RightArrowX,TaskbarY+4,TASKBAR_SCROLL_W,TASKBAR_BUTTON_H)) {
                                      UINTN BarTotal = 0;
                                      for (UINTN i = 0; i < APP_COUNT; i++)
                                        if (gAppRegistry[i].InBar && gAppRegistry[i].Win && gAppRegistry[i].Win->IsVisible) BarTotal++;
                                        if (gTaskbarScroll + VisibleCount < BarTotal) gTaskbarScroll++;
                                        return;
                                    }
                                    INT32 PowerX = (INT32)gScreenWidth - TASKBAR_POWER_W - 4;
                                    if (IsInRect(gMouseX,gMouseY,PowerX,TaskbarY+4,TASKBAR_POWER_W,TASKBAR_BUTTON_H)) {
                                      gShowPowerDialog = TRUE;
                                      return;
                                    }
                                    return;
                                  }

                                  for (INT32 i=(INT32)gWindowCount-1;i>=0;i--) {
                                    UEFI_WINDOW *Win=gWinOrder[i];
                                    if (!Win||!Win->IsVisible||Win->IsMinimized) continue;
                                    if (IsInRect(gMouseX,gMouseY,Win->X,Win->Y,Win->W,26)) {
                                      BringToFront(Win);
                                      if (HasCustomChrome(Win)) {
                                        if (Win->Input) Win->Input(Win, gMouseX, gMouseY, Click, LastClick);
                                        if (Win->IsVisible) {
                                          Win->IsDragging = TRUE;
                                          Win->DragOffsetX = gMouseX - Win->X;
                                          Win->DragOffsetY = gMouseY - Win->Y;
                                        }
                                        return;
                                      }
                                      INT32 BtnW=24;
                                      INT32 CloseX=Win->X+Win->W-BtnW;
                                      INT32 MaxX=CloseX-BtnW;
                                      INT32 MinX=MaxX-BtnW;
                                      if (IsInRect(gMouseX,gMouseY,CloseX,Win->Y,BtnW,26)) { Win->IsVisible=FALSE; gDesktopDirty=TRUE; }
                                      else if (IsInRect(gMouseX,gMouseY,MaxX,Win->Y,BtnW,26)) { ToggleWindowMaximize(Win); gDesktopDirty=TRUE; }
                                      else if (IsInRect(gMouseX,gMouseY,MinX,Win->Y,BtnW,26)) { Win->IsMinimized=TRUE; gDesktopDirty=TRUE; }
                                      else { Win->IsDragging=TRUE; Win->DragOffsetX=gMouseX-Win->X; Win->DragOffsetY=gMouseY-Win->Y; }
                                      return;
                                    }
                                    if (IsInRect(gMouseX,gMouseY,Win->X,Win->Y+26,Win->W,Win->H-26)) {
                                      BringToFront(Win);
                                      if (Win->Input) Win->Input(Win,gMouseX,gMouseY,Click,LastClick);
                                      return;
                                    }
                                  }
                                }

                                EFI_STATUS EFIAPI UefiMain(IN EFI_HANDLE ImageHandle, IN EFI_SYSTEM_TABLE *SystemTable) {
                                  EFI_STATUS Status = gBS->LocateProtocol(
                                    &gEfiGraphicsOutputProtocolGuid, NULL, (VOID **)&gGop);
                                  if (EFI_ERROR(Status)) return Status;
                                  if (gGop == NULL || gGop->Mode == NULL || gGop->Mode->Info == NULL)
                                    return EFI_UNSUPPORTED;

                                  /* Use the working native HDA backend; keep PIT speaker fallback. */
                                  (VOID)DiscoverAudioController();

                                  if (gAudioControllerKind == AudioControllerHda) {
                                    (VOID)InitializeHdaController();

                                    if (!EFI_ERROR(gHdaInitStatus) &&
                                      gHdaCodecPresenceMask != 0 &&
                                      !EFI_ERROR(QueryHdaCodec())) {
                                      (VOID)DiscoverHdaSpeakerPin();
                                      }
                                  }

                                  gScreenWidth = gGop->Mode->Info->HorizontalResolution;
                                  gScreenHeight = gGop->Mode->Info->VerticalResolution;
                                  gPixelsPerScanLine = gGop->Mode->Info->PixelsPerScanLine;
                                  if (gScreenWidth < 2 || gScreenHeight == 0 ||
                                    gPixelsPerScanLine < gScreenWidth)
                                    return EFI_UNSUPPORTED;
                                  gFrameBuffer=(UINT32*)(UINTN)gGop->Mode->FrameBufferBase;
                                  UINTN FrameBufferSize=gPixelsPerScanLine*gScreenHeight*sizeof(UINT32);
                                  Status=gBS->AllocatePool(EfiLoaderData,FrameBufferSize,(VOID**)&gBackBuffer);
                                  if (EFI_ERROR(Status)) gBackBuffer=gFrameBuffer;

                                  ResetClip();

                                  EFI_HANDLE *PointerHandles=NULL;
                                  UINTN NumHandles=0;
                                  Status=gBS->LocateHandleBuffer(ByProtocol,&gEfiSimplePointerProtocolGuid,NULL,&NumHandles,&PointerHandles);
                                  if (!EFI_ERROR(Status)) {
                                    for (UINTN i=0;i<NumHandles&&gNumMouseDevices<MAX_POINTER_DEVICES;i++) {
                                      EFI_SIMPLE_POINTER_PROTOCOL *Ptr=NULL;
                                      if (!EFI_ERROR(gBS->HandleProtocol(PointerHandles[i],&gEfiSimplePointerProtocolGuid,(VOID**)&Ptr))) {
                                        gMouseDevices[gNumMouseDevices++]=Ptr;
                                        Ptr->Reset(Ptr,TRUE);
                                      }
                                    }
                                    gBS->FreePool(PointerHandles);
                                  }
                                  gBS->LocateProtocol(&gEfiAbsolutePointerProtocolGuid,NULL,(VOID**)&gAbsMouse);
                                  if (gAbsMouse) gAbsMouse->Reset(gAbsMouse,TRUE);

                                  CalibrateTsc();
                                  InitWindowRegistry();
                                  ResetSnakeGame();
                                  ResetTetris();
                                  G2048Reset();
                                  MSReset();
                                  PongResetBall(1);
                                  SolNewGame();
                                  RefreshFileList();
                                  StoreInit();
                                  StoreResizeWindow();
                                  ShowStartupScreen();

                                  BOOLEAN LastLeftClick=FALSE;

                                  while (TRUE) {
                                    BOOLEAN LeftClick=FALSE;
                                    if (gFileDlgMode == FILEDLG_NONE) {
                                      PollNewAppsKeyboard();
                                      PollKeyboard();
                                    }
                                    PollMouse(&LeftClick);
                                    if (gFileDlgMode != FILEDLG_NONE) FileDialogHandleInput(LeftClick, LastLeftClick);

                                    if (gJumpscareActive && gJumpscareSoundPending) {
                                      gJumpscareSoundPending = FALSE;
                                      PlayJumpscareBeep();
                                    }
                                    if (gJumpscareActive || gJumpscareMessage) UpdateJumpscare();

                                    RestoreUnderCursor();

                                    if (gJumpscareActive) { ResetClip(); RenderJumpscare(); }
                                    else if (gJumpscareMessage) { ResetClip(); RenderJumpscareMessage(); }
                                    else if (gInShellMode) { ResetClip(); RenderShellMode(); }
                                    else {
                                      ResetClip();
                                      BOOLEAN NeedFullRedraw = gDesktopDirty;
                                      BOOLEAN ForceRedraw = gRedrawWindows || NeedFullRedraw;
                                      gRedrawWindows = FALSE;
                                      BOOLEAN WallpaperWillRebuild = gWallpaperCacheDirty;
                                      RenderNewWallpaper();

                                      if (WallpaperWillRebuild)
                                        ForceRedraw = TRUE;

                                      /* Repaint all windows over the animated Sandbox. */
                                      if (gSandboxWin.IsVisible &&
                                        !gSandboxWin.IsMinimized &&
                                        !gSandboxPaused) {
                                        ForceRedraw = TRUE;
                                        }

                                        /* Keep updating particles even when other windows cover Sandbox. */
                                        UpdateSandbox();
                                      if (gSnakeWin.IsVisible&&!gSnakeWin.IsMinimized) {
                                        gSnakeTick++;
                                        if (gSnakeTick%5==0) UpdateSnakeGame();
                                      }

                                      if (gTetrisWin.IsVisible && !gTetrisWin.IsMinimized && !gTetrisGameOver) {
                                        EFI_TIME TetrisTime;
                                        if (!EFI_ERROR(gRT->GetTime(&TetrisTime, NULL))) {
                                          if (TetrisTime.Second != gTetrisLastSecond) {
                                            gTetrisLastSecond = TetrisTime.Second;
                                            UpdateTetris();
                                          }
                                        }
                                      }

                                      if (gPongWin.IsVisible && !gPongWin.IsMinimized && !gPongGameOver) {
                                        UpdatePong();
                                      }

                                      if (gStopwatchRunning) {
                                        EFI_TIME StopwatchTime;
                                        if (!EFI_ERROR(gRT->GetTime(&StopwatchTime,NULL))) {
                                          if (StopwatchTime.Second != gStopwatchLastSecond) {
                                            gStopwatchLastSecond = StopwatchTime.Second;
                                            gStopwatchTicks++;
                                            if (gStopwatchTicks > 359999) gStopwatchTicks = 0;
                                          }
                                        }
                                      }

                                      if (gAnimPlaying && gSettingAnimations) {
                                        gAnimTickCount++;
                                        if (gAnimTickCount>=gAnimSpeedDelay) {
                                          gAnimTickCount=0;
                                          gViewFrameIdx=(gViewFrameIdx+1)%gAnimFrameCount;
                                        }
                                      }

                                      UpdatePianoTick();
                                      UpdateScarletFire();

                                      /*
                                       * Find the lowest visible animated window.
                                       * Windows above it must also be repainted so an
                                       * animated window cannot overwrite foreground windows.
                                       * gWinOrder is ordered from back to front.
                                       */
                                      UINTN FirstAnimatedWindow = gWindowCount;

                                      for (UINTN i = 0; i < gWindowCount; i++) {
                                        UEFI_WINDOW *Win = gWinOrder[i];
                                        if (Win && Win->IsVisible && !Win->IsMinimized) {
                                          BOOLEAN Animated =
                                          (Win == &gSnakeWin) ||
                                          (Win == &gTetrisWin) ||
                                          (Win == &gPongWin) ||
                                          (Win == &gAnimViewWin) ||
                                          (Win == &gMusicWin && gMusicPlaying) ||
                                          (Win == &gTextTermWin && gGuiMatrixActive) ||
                                          (Win == &gTexLagAppWin && gTLPhysicsEnabled);

                                          if (Animated && i < FirstAnimatedWindow) {
                                            FirstAnimatedWindow = i;
                                          }
                                        }
                                      }

                                      for (UINTN i = 0; i < gWindowCount; i++) {
                                        UEFI_WINDOW *Win = gWinOrder[i];
                                        if (Win && Win->IsVisible && !Win->IsMinimized &&
                                          (ForceRedraw || i >= FirstAnimatedWindow)) {
                                          UINTN SavedScale = gFontScale;
                                        if (Win->IsMaximized && gFontScale < 2) {
                                          gFontScale = 2;
                                        }
                                        SetClip(Win->X, Win->Y, Win->W, Win->H);
                                        Win->Render(Win);
                                        ResetClip();
                                        gFontScale = SavedScale;
                                          }
                                      }

                                      ProcessInput(LeftClick,LastLeftClick);
                                      UpdateTexLagApp(LeftClick, LastLeftClick);

                                      if (gWallpaperAnimate && gSettingAnimations &&
                                        (gWallpaperMode == 4 || gWallpaperMode == 5 ||
                                        gWallpaperMode == 8 || gWallpaperMode == 9 ||
                                        gWallpaperMode == 10)) {
                                        gWallpaperPhase += 3;
                                      gWallpaperCacheDirty = TRUE;
                                        }

                                        RenderTaskbarAndStartMenu();
                                        FileDialogRender();
                                        SaveUnderCursor(gMouseX, gMouseY);
                                        DrawMouseCursor(gMouseX,gMouseY);
                                    }

                                    SwapBuffers();
                                    LastLeftClick=LeftClick;

                                    FrameDelayTsc(gFrameDelayUs);

                                    gFrameCounter++;
                                    {
                                      UINT64 now = read_tsc();
                                      if (gTscPerUs > 0 &&
                                        (now - gFpsWindowStart) >= (gTscPerUs * 1000000ULL)) {
                                        gFps = gFrameCounter;
                                      gFrameCounter = 0;
                                      gFpsWindowStart = now;
                                        }
                                    }
                                  }

                                  return EFI_SUCCESS;
                                }
