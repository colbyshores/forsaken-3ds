
/*===================================================================
	Include Files...
===================================================================*/

#include "game/main.h"
#include "game/debugview.h"
#include "util/platform.h"
#include "audio/music.h"

#include <stdio.h>
#include <stdarg.h>
#include <math.h>

#include "math/new3d.h"
#include "math/quat.h"
#include "game/compobjects.h"
#include "game/bgobjects.h"
#include "game/object.h"
#include "net/networking.h"
#include "audio/sfx.h"
#include "rendering/text.h"
#include "input/input.h"
#include "input/controls.h"
#include "data/config.h"
#include "ui/title.h"
#include "ui/text_entry.h"
#include "net/multiplayer.h"
#include "rendering/2dtextures.h"
#include "data/mload.h"
#include "game/primary.h"
#include "game/secondary.h"
#include "game/triggers.h"
#include "game/pickups.h"
#include "game/models.h"
#include "game/camera.h"
#include "game/models.h"
#include "rendering/polys.h"
#include "rendering/2dpolys.h"
#include "rendering/screenpolys.h"
#include "ui/local.h"
#include "rendering/lines.h"
#include "data/loadsave.h"

#include "net/net.h"
#include "game/restart.h"
#include "ui/version.h"
#include "ui/update.h"
#include "ui/product_version.h"
#include "game/singleplayer.h"
#include "util/util.h"
#include "scripting/lua_config.h"
#include "net/net_tracker.h"
#include "scripting/lua_games.h"
#include "util/timer.h"
#include "rendering/render.h"
#include "rendering/stereo_style.h"
#include "data/file.h"
#include "game/oct2.h"
#include "data/tload.h"
#include "data/mxaload.h"
#include "game/enemies.h"
#include "game/skin.h"
#include "game/water.h"
#include "world/node.h"


constexpr int MAX_SAVEGAME_SLOTS = 16;
#define MAX_PILOTNAME_LENGTH	(MAX_PLAYER_NAME_LENGTH - 1)

//#pragma optimize( "gty", on )

bool SpaceOrbSetup = false;

constexpr int MAX_KEYDEF_PAGES = (4);
constexpr size_t KEYDEF_LABEL_SIZE = 24;	// a key definition's "selected/total" label: two ints
int CurrentPage = 0;
int MaxPage = 0;
void MenuItemSelect( MENUITEM * item );
void MenuItemDrawPageName( MENUITEM *Item );
void InitKeyDef( MENU *Menu );
void InitKeyDefPage( MENU *Menu );
void DrawKeyDefPage( MENUITEM *item );
void DrawKeyDefHelp1( MENUITEM *item );
void DrawKeyDefHelp2( MENUITEM *item );
void DrawKeyDefHelp3( MENUITEM * Item );
void DrawFlatMenuKeyLeftArrowText( MENUITEM *Item );
void DrawFlatMenuKeyLeftArrow( MENUITEM *Item );
void DrawFlatMenuKeyRightArrowText( MENUITEM *Item );
void DrawFlatMenuKeyRightArrow( MENUITEM *Item );
void DrawFlatMenuKeyNum( MENUITEM *Item );
static void KeyDelete( DEFKEY *kdef, int key );
static void KeyDeleteRepeating( DEFKEY *key );
static void KeySelect( DEFKEY *kdef, int key );

bool DeletePilot( LIST *l, int item );
void MoveConfigFile( MENU *Menu );

void ProcessTextItems (void);

/* Update menu: one flat VDU panel shown from the title screen. The labels are
 * rewritten each frame from the updater snapshot; only the two actions are
 * selectable. */
static char UpdateTitleText[32] = "update available";
static char UpdateStatusText[64] = "";
static char UpdatePrimaryText[32] = "install now";
static char UpdateSecondaryText[32] = "not now";
/* TEXTINFO::oldtext is MAX_TEXT_LENGTH bytes; keeping this buffer the same
 * size prevents CheckForRefresh from restarting on every frame. */
static char UpdateDetailText[MAX_TEXT_LENGTH] = "";
/* How long the update menu's text takes to fade up once the green panel has
 * slid into place. */
constexpr float UPDATE_TEXT_FADE_TIME = 0.35F;
static void UpdateMenuEntry( MENU * Menu );
static void UpdatePrimaryAction( MENUITEM * Item );
static void UpdateSecondaryAction( MENUITEM * Item );
static void UpdateMenuRefresh( void );

GameComplete GameCompleted = GameComplete::NotComplete;

constexpr int NUM_TITLE_LOOPS = 2;
constexpr int TITLE_LOOP_DiscAmbience = 0;
constexpr int TITLE_LOOP_VduAmbience = 1;
u_int32_t TitleLoopId[ NUM_TITLE_LOOPS ];

bool JoystickInput = true;

bool CTF = false;
bool NeedFlagAtHome = true;
bool CanCarryOwnFlag = false;
bool OwnFlagTeleportsHome = true;

HudOptions HudOpts;
MessageColours MsgColours;


int	NetUpdateIntervalCmdLine = 0;
int	GoalScore = 5;
int BountyBonusInterval = 10;

float LevelTimeTaken;

bool NoMenuBack = false;

int16_t DummyTextureIndex;

#define DEFAULT_CONFIG_FILE		DEFAULT_PLAYER_NAME".txt"

char	*config_name = nullptr;
char	old_config[256] = "";
char	biker_config[256] = DEFAULT_CONFIG_FILE;
char	biker_name[256] = DEFAULT_PLAYER_NAME;
char	bike_name[16];
char	biker_text[512];
bool	quitting = false;

MENU *LastMenu;
int16_t	SelectedBike = 0; //MODEL_Borg;
int16_t	NumTitleModelsToLoad;
u_int16_t	BackgroundModel[NUMOFTITLEMODELS];

/*===================================================================
		Mode changing stuff..
===================================================================*/
LIST	ModeList = { 0 };
int		WhichMode[ MAXLISTITEMS ];
SLIDER GammaSlider = {50, 300, 10, 100, 0, 0.0F, 0.0F, 0, false, nullptr, nullptr, SetGamma };

/*===================================================================
		Level changing stuff..
===================================================================*/
LIST	LevelList = { 0 };
char SelectedLevel[128];
char SelectedLevelText[MAX_LEVEL_TEXT_LENGTH];

/*===================================================================
		Joystick stuff..
===================================================================*/
LIST	JoystickList = { 0 };
char	AxisExtremeLeftText[64];
char	AxisExtremeRightText[64];
LIST ShipActionList = { 0 };
LIST JoystickAxisList = { 0 };
LIST AxisActionList = { 0 };
bool AxisInvert = false;
bool FineControl = false;
SLIDER DeadzoneSlider = {0, 100, 5, 30 };
SLIDER SensitivitySlider = {0, 100, 5, 50 };
SLIDER AxisSlider;
SLIDER AxisActionSlider;
int AxisMap[MAX_JOYSTICK_AXIS];
int JoystickMap[MAX_JOYSTICKS];
constexpr int NUM_AXIS_TEST_SCRPOLYS = 2;
u_int16_t AxisTestScrPoly[NUM_AXIS_TEST_SCRPOLYS];
constexpr int AXISTEST_XPos = 20;
constexpr int AXISTEST_YPos = 150;
constexpr int AXISTEST_Width = 160;
constexpr int AXISTEST_Height = 10;
constexpr int AXISTEST_PtrWidth = 30;
float AxisPtr_ymin, AxisPtr_ymax, AxisPtr_mid;

bool InTitleRoom;

/*===================================================================
		Error message stuff..
===================================================================*/
char ErrorMessage[256];
char NotifyMessage[ 256 ];
int	ErrorMoveBackBy;
MENU * ErrorNewMenu;
bool IgnoreMenuFuncs = false;

/*===================================================================
		Fucntions without a header..
===================================================================*/
void InitBattleMenu( MENU *Menu );
void InitInGameLevelSelect( MENU *menu );
const char *CTF_Type( SLIDER *s );
void InGameSaveASinglePlayerGame( MENUITEM *item );
char TypeFileName( TEXT *t, char c );
void LoadLevelText( MENU *Menu );
void ToggleBikeEngines( MENUITEM *Item );
void DrawHelpKey( MENUITEM * Item );
void DrawNameVar( MENUITEM * Item );
void ExitDetailLevels( MENU *Menu );
void NewInitBikeMenu ( MENU *Menu);
void InitBikerMenu( MENU *Menu );
void InitBikeComputerMenu( MENU *Menu );
void ExitBikerMenu( MENU *Menu );
void InitBikeListVDU( MENU *Menu );
void InitLevelSelectVDU( MENUITEM *Item );
void InitBikeList( MENU *Menu );
void InitControls( MENU *Menu );
void ExitControls( MENU *Menu );
void InitVDUPilotMenu ( MENU *Menu );
void InitPilotMenu( MENU *Menu );
void SelectPilot( MENUITEM *item );
void InitPilotName( MENU *menu );
void SetPilotName( MENUITEM *item );
void SetPilotNameInGame( MENUITEM *item );
void InitPilotReName( MENU *menu );
void RenamePilotName( MENUITEM *item );
void InitStartMenu( MENU *Menu );
void ExitInGameMenu( MENU *Menu );
void InitMultiplayerHostVDUPeerPeer( MENU *Menu );
void ExitMultiplayerHostVDUPeerPeer( MENU *Menu );
void RedrawMultiplayerHostVDUPeerPeer( int * i );
void InitSinglePlayerGame( MENU *Menu );
void InitTitleLoad( MENU *Menu );
void ExitTitleLoad( MENU *Menu );
void InitBikerName( char *name );
void SetAutolevel( MENUITEM *item );
void ExitBikeSelection( MENUITEM * menu );
void ExitBikeComputerSelection( MENUITEM * item );
void InitDebugMenu( MENU *Menu );
void InitDebugMode( MENU *Menu );
void InitRoomList( void );
void SetRoomName( MENUITEM *item );
void ChooseRoom( MENUITEM *item );
void DebugModeChanged( MENUITEM *item );
void SavePickups( MENUITEM *item );
void ShowNodeToggle( MENUITEM *item );
void ShowStartPointsToggle( MENUITEM *item );
void InitLoadSavedGameList( MENU * Menu );
void WatchPlayerSelected( MENUITEM *Item);

char *SearchKey( char c );

void ExitLevelSelect( MENU * Menu );
void GoToStats( MENUITEM *Item );
void GetSavedGameData( void );

bool TintModelVertices( u_int16_t Model, float percent, EXCLUDEDVERTICES *Exclude );
void GetExtremeOffsets( u_int16_t Model, PLANE *plane, float *minoffset, float *maxoffset );
bool TintOneVertex( u_int16_t Model, u_int16_t Group, u_int16_t Mesh, int VertexNo, float tr, float tg, float tb, float ta );

bool CompareVectors(VECTOR vector1, VECTOR vector2);
void SetDiscStatus(MENU *menu);
void PlaceObjects (void);
void HighlightDisc(int disc);
void ResetDisc(int disc);
void ExpandDiscs(void);
void SetUpRotate(int disc);
/* Which discs RotateDiscs turns, and which way the difficulty disc steps. */
enum class RotateDisc : int
{
	All,
	DifficultyForward,
	DifficultyBack,
};
void RotateDiscs(int disc, RotateDisc OneOnly);
void WiggleDiscs(void);
void SetTextures (MENU *menu);
void InitDifficultyLevel ( MENU *Menu );
void DifficultySet (MENUITEM *item);
void KillTextInfo ( TEXTINFO *TextInfo );

void SetInitialTitleParams();
void RotateHoloLight(void);
void PulsateVDU(void);
void MorphHoloLight(void);

bool ListDelete( LIST *l, int item );

const char *AxisName( SLIDER *s );
const char *AxisActionName( SLIDER *s );
bool SetAxisSlider( SLIDER *s );
bool SetAxisActionSlider( SLIDER *s );

void InitHostMenu( MENU *Menu );
void HostListPlayerSelected( MENUITEM *Item );
void InitWatchList( MENU *Menu );

/**************************
new text functions
***************************/
bool DrawTextEditCursor( TEXTINFO *TextInfo, int font );
void GetTextPos(TEXTINFO *TextInfo, float *xpos, float *ypos, int line, float totalheight);
bool DisplayTextCharacter(TEXTINFO *TextInfo, int line, int pos, int font, float totalheight);
void Print3Dots(TEXTINFO *TextInfo, float totalheight);
void DisplayTextItem (TEXTINFO *TextInfo);
void GetFinalChars( TEXTINFO *TextInfo, int currentpos, int length);
void PrintTextItem (TEXTINFO *TextInfo);
bool FormatTextItem(int start, int end, TEXTINFO *TextInfo, bool *newline);
int GetScreenFont(int fontsize);
bool Plot2dBox (TEXTINFO *TextInfo);
void InitScreenFonts (void);
TEXTINFO *InitTextInfo( void );
void DrawLeftArrow( MENUITEM *Item );
void DrawRightArrow( MENUITEM *Item );
void DrawFlatMenuList( MENUITEM *Item );
void DrawSplitMenuList( MENUITEM *Item );
void AddToFlatMenuList( MENUITEM *Item );
void DrawFlatMenuText( MENUITEM *Item );
void DrawFlatTextStatus( MENUITEM *Item );
void DrawFlatMenuItem( MENUITEM *Item );
TEXTINFO * DrawFlatToggleStatus( MENUITEM *Item );
void UpdateSlider (MENUITEM *Item);
void DrawFlatSliderStatus( MENUITEM *Item );
void SelectFlatRadioButton( MENUITEM *Item );
void SelectFlatMenuToggle( MENUITEM *Iem );
void SelectMultiToggle( MENUITEM *Item );
void DrawFlatMenuToggle( MENUITEM *Item );

void DrawMessagesToggle( MENUITEM *Item);	// message colour toggle - in game

int MatureContent;
int InGameMenuColour;

void DrawColToggle( MENUITEM *Item);			// collisoin perspective - in game
void Draw3DStyleSlider( MENUITEM *Item);		// 3D style (Deep/Classic) in the old in-game menu
void SelectFlatMenuKey( MENUITEM *Item );
void CheckKeysForChanges( void );
void DrawFlatMenuKeyText( MENUITEM *Item );
void DrawFlatMenuKey( MENUITEM *Item );
void DrawFlatRadioButton( MENUITEM *Item );
void ProcessFlatSliders(void);
void RedrawFlatMenuSlider( MENUITEM *Item );
SLIDER *GetSlider( MENUITEM *Item, int *slidertype );
void DrawFlatMenuSlider( MENUITEM *Item );
void DrawFlatMenuName (MENUITEM *Item);
void DrawGeneralWeaponText( MENUITEM *Item );
void DrawGeneralWeapons( MENUITEM *Item );
void DrawSecondaryWeapons( MENUITEM *Item );
void StoreWeaponOrder( MENU *Menu );
void DrawPrimaryWeapons( MENUITEM *Item );
void GetBikeDetails(int Bike, MENUITEM *item);
void SelectFlatMenutext( MENUITEM *Item );
void SendTitleMessage(MENUITEM *Item);
void PrepareNextLevelStart( MENU *Menu );
void HostAboutToStart( MENUITEM *Item );
void ExitSoundMenu( MENU *Menu );
void SendQuickText( MENUITEM *Item );
void SendQuickTextWhisper( MENUITEM *Item );
void InitCrystalsFoundText( MENU *Menu );
void SelectGoldBarModel( MENU *Menu );
void AfterSpecialMessage( MENUITEM *Item );
void NextLevelOrGameComplete( MENUITEM *Item );
bool SetUpLines (u_int16_t Model, PLANE plane, VECTOR *rot);
void KillLines(void);
void GetVduTextFormattingInfo (TEXT *t);
void RestoreDefaultControlSettings( MENUITEM *Item );
void PlayCursorSfx( void );
void AddBikeArrow( char *name, size_t size, int num );
void CheckMenuTimer( void );

/********************
Event Functions
*********************/
float GetEventCurrentTime(TITLE_EVENT *TitleEvent);
void InitEventGeneralPan(TITLE_EVENT *TitleEvent);
void InitEventDiscPan(TITLE_EVENT *TitleEvent);
void EventDiscPan(TITLE_EVENT *TitleEvent);
void ExitEventDiscPanFromRight(TITLE_EVENT *TitleEvent);
void ProcessEvents(void);
void ProcessTimers(void);
void SinPan2(VECTOR ViewFrom, VECTOR ViewTo, VECTOR *CurrentView,
			 VECTOR LookFrom, VECTOR LookTo, VECTOR *CurrentLook, float Time);
void InitEventRightVDUPan(TITLE_EVENT *TitleEvent);
void EventRightVDUPan(TITLE_EVENT *TitleEvent);
void ExitEventVDUPan(TITLE_EVENT *TitleEvent);
void InitEventLeftVDUPan(TITLE_EVENT *TitleEvent);
void EventLeftVDUPan(TITLE_EVENT *TitleEvent);
void ResetAllEvents(void);
void InitEventRotateOutRightVDU(TITLE_EVENT *TitleEvent);
void EventRotateOutRightVDU(TITLE_EVENT *TitleEvent);
void ExitEventRotateOutVDU(TITLE_EVENT *TitleEvent);
void RotateVDU2(float time, float start, float end);
void RotateBracket(float time, float start, float end);
void InitEventRotateInRightVDU(TITLE_EVENT *TitleEvent);
void EventRotateInRightVDU(TITLE_EVENT *TitleEvent);
void InitEventRotateOutLeftVDU(TITLE_EVENT *TitleEvent);
void EventRotateOutLeftVDU(TITLE_EVENT *TitleEvent);
void InitEventRotateInLeftVDU(TITLE_EVENT *TitleEvent);
void EventRotateInLeftVDU(TITLE_EVENT *TitleEvent);

void InitEventDarkenRoom(TITLE_EVENT *TitleEvent);
void EventDarkenRoom(TITLE_EVENT *TitleEvent);

void InitEventLightenRoom(TITLE_EVENT *TitleEvent);
void EventLightenRoom(TITLE_EVENT *TitleEvent);

void InitEventFadeOnHoloLight(TITLE_EVENT *TitleEvent);
void TriggerBikeSpeech( TITLE_EVENT *TitleEvent );
void EventFadeOnHoloLight(TITLE_EVENT *TitleEvent);

void InitEventFadeOffHoloLight(TITLE_EVENT *TitleEvent);
void ExitEventFadeOffHoloLight(TITLE_EVENT *TitleEvent);
void EventFadeOffHoloLight(TITLE_EVENT *TitleEvent);


void InitEventRaiseHoloPad(TITLE_EVENT *TitleEvent);
void EventRaiseHoloPad(TITLE_EVENT *TitleEvent);
void InitEventLowerHoloPad(TITLE_EVENT *TitleEvent);
void EventLowerHoloPad(TITLE_EVENT *TitleEvent);
void InitEventJudderHoloPad(TITLE_EVENT *TitleEvent);
void ExitEventDiscPanInit( TITLE_EVENT *TitleEvent );
void InitEventLowerStack( TITLE_EVENT *TitleEvent );
void EventJudderHoloPad(TITLE_EVENT *TitleEvent);
void EventDiscPanInit(TITLE_EVENT *TitleEvent);
void InitEventDiscPanFromRightInit(TITLE_EVENT *TitleEvent);
void EventLowerStack(TITLE_EVENT *TitleEvent);
void ExitEventLowerStack(TITLE_EVENT *TitleEvent);
void InitEventJudderStack(TITLE_EVENT *TitleEvent);
void EventJudderStack(TITLE_EVENT *TitleEvent);
void InitEventExpandBike(TITLE_EVENT *TitleEvent);
void InitEventExpandCrystal(TITLE_EVENT *TitleEvent);
void DarkenRoomForStart( MENU *Menu );
void RotateDiscStack(float theta);

void InitEventShrinkBike(TITLE_EVENT *TitleEvent);

void KillBikeChar(MENU *Menu);
void KillLevelPic( MENU *Menu );
void LoadBikeChar(MENUITEM *Item);
void LoadLevelPic(MENUITEM *Item);
void KillBikeCharPic( MENU *Menu );
bool LoadGeneralPic(float xmin, float ymin, float xmax, float ymax, FRAME_INFO **header, int *frame, u_int16_t *scrpoly, bool *displayed);
void LoadSavedGamePic( char *file );

void ExitEventRaiseHolopad(TITLE_EVENT *TitleEvent);
void ExitEventJudderHoloPad(TITLE_EVENT *TitleEvent);


void InitStartDiscPanTimer (TITLE_EVENT_TIMER *TitleEventTimer);
void InitGeneralTimer( TITLE_EVENT_TIMER *TitleEventTimer );
void InitRightDiscPanTimer(TITLE_EVENT_TIMER *TitleEventTimer);
void InitLeftDiscPanTimer (TITLE_EVENT_TIMER *TitleEventTimer);
void InitRightVDUPanTimer (TITLE_EVENT_TIMER *TitleEventTimer);
void InitLeftVDUPanTimer (TITLE_EVENT_TIMER *TitleEventTimer);
void ChooseDiscTimer (TITLE_EVENT_TIMER *TitleEventTimer);
void InitVisualsTimer (TITLE_EVENT_TIMER *TitleEventTimer);
void NewMenuSelectMode( MENUITEM *Item );
bool ProcessSlider2( int Key );
void SelectConnectionToStart (MENUITEM *Item);
void SelectConnectionToJoin (MENUITEM *Item);
void GetInitialPlayers ( MENU *menu );
void DrawReadyStatus( MENUITEM *Item );
void InitJoystickList ( MENU *Menu );
void SelectConfigureAxisMenu ( MENUITEM *Item );
void InitJoystickAxisConfig ( MENU *Menu);
void InitShipActionList( void );
void CheckJoyAxis( int *dummy );
void ExitJoySetup( MENU *Menu );
void ChooseJoyAxis( MENUITEM *Item );
void SetAxis( MENU *Menu );
void SetAxisInv( MENUITEM *Item );
void SetAxisFineControl( MENUITEM *Item );
void SetAxisDeadzone( MENUITEM *Item );
void SetAxisSensitivity( MENUITEM *Item );
void UpdateAxisPtr( float pos );
void ExitMouseSetup( MENU *Menu );
void GoToNextLevel( MENUITEM *Item );
void TitleLoadGame( MENUITEM *Item );
void StartTimer( int timer );
void SaveMacros( MENUITEM *Item );
bool SetWaterDetail( SLIDER *slider );
bool SetTextScale( SLIDER *slider );
bool SetNumPrimaryPickups( SLIDER *slider );
void InitHostWaitingToStart( MENU *Menu );

/***********************************
Highlight box functions
***********************************/
u_int16_t PlotHighlightPoly (float xmin, float ymin, float xmax, float ymax, u_int8_t r, u_int8_t g, u_int8_t b);
void DrawHighlightBox(TEXTINFO *TextInfo, u_int8_t r, u_int8_t g, u_int8_t b);
bool ProcessWeaponOrder ( int Key );

/***********************************
text messaging
***********************************/
void GetTitleMessage(void);

/*===================================================================
	MultiPlayer Stuff...
===================================================================*/


enum
{
	BIKE_FEATURE_Speed,
	BIKE_FEATURE_Accel,
	BIKE_FEATURE_Handling,
	BIKE_FEATURE_Power,
	BIKE_FEATURE_Shield,
	BIKE_FEATURE_Hull,
	BIKE_FEATURE_Missiles,
	BIKE_FEATURE_Ammo,
};

constexpr int TITLE_TEXT_MSGS_STORED = 6;
char TitleMessage[TITLE_TEXT_MSGS_STORED][MAXTEXTMSG];

void SelectKeyDef( MENUITEM *Item );
void DrawKeyDef( MENUITEM *Item );

int SpeedFeat			= BIKE_FEATURE_Speed;
int AccelFeat			= BIKE_FEATURE_Accel;
int HandleFeat			= BIKE_FEATURE_Handling;
int ShieldFeat			= BIKE_FEATURE_Shield;
int HullFeat			= BIKE_FEATURE_Hull;
int	OriginalSelection	= 0;
int	OriginalSliderValue;
int Team1				= 0;
int Team2				= 1;
int Team3				= 2;
int Team4				= 3;
int FramesIgnored		= 0;
int	DifficultyLevel		= DIFF_Norm;
int	GameType			= GAME_Normal;

// these are really only meant for displaying in create game menu
// the order of this list must match the order of game_t
const char *GameTypeNameTable[7] = {
	LT_MENU_NEW_CreateGame9,  /*"free for all"*/
	LT_MENU_NEW_CreateGame12, /*"flag chase"*/
	LT_MENU_NEW_CreateGame13, /*"bounty hunt"*/
	LT_MENU_NEW_CreateGame14, /*"Team bounty hunt"*/
	LT_MENU_NEW_CreateGame10, /*"team game"*/
	LT_MENU_NEW_CreateGame11  /*"capture the flag"*/
};
char GameTypeName[128] = "";

float Pulse = 0.0F;

BYTE TeamNumber[MAX_PLAYERS];
BYTE HostGamePlayersWhoIAm[ MAX_PLAYERS ];

LIST TeamList[MAX_TEAMS];
LIST LoadSavedGameList		= { 0 };
LIST PlayersList					= { 0 };
LIST PilotList						= { 0 };
LIST HostPlayersList				= { 0 };
LIST BikeList						= { MAXBIKETYPES, 8, 0, 1, { "Lokasenna", "Beard", "L.A. Jay", "Ex-Cop", "Rex Hardy", "Foetoid", "Nim Soo Sun", "Nutta", "Sceptre", "Jo", "Cuvel Clark", "HK 5", "Nubia", "Mofisto", "Cerbero", "Slick", "FlyGirl" }, 0, 0 };
LIST BikeComputerList			= { MAXBIKECOMPTYPES, 8, 0, 1, { "phil 3b", "brenda", "lani-1", "Lepracom", "Roadster" },  0, 0 };
LIST RoomList						= { 0, 10 };
LIST *CurrentList					= nullptr;
TEXT TitlePlayerMessage		= { 0, 0, "", SendTitleMessage, MAXTEXTMSG, nullptr };
TEXT PilotNameInGame			= { 0, 0, DEFAULT_PLAYER_NAME, SetPilotNameInGame, MAX_PILOTNAME_LENGTH, TypeFileName };
TEXT PilotName					= { 0, 0, DEFAULT_PLAYER_NAME, SetPilotName, MAX_PILOTNAME_LENGTH, TypeFileName };
TEXT PilotReName				= { 0, 0, DEFAULT_PLAYER_NAME, RenamePilotName, MAX_PILOTNAME_LENGTH, TypeFileName };
TEXT RoomName					= { 0, 0, "room", SetRoomName };
TEXT MacroText1					= { 0, 0, LT_MacroText1/*"you ugly son of a bitch..."*/, SaveMacros };
TEXT MacroText2					= { 0, 0, LT_MacroText2/*"Time to die..."*/, SaveMacros };
TEXT MacroText3					= { 0, 0, LT_MacroText3/*"I will tear your soul apart..."*/, SaveMacros };
TEXT MacroText4					= { 0, 0, "", nullptr };
TEXT QuickText					= { 0, 0, "", SendQuickText };
TEXT QuickTextWhisper			= { 0, 0, "", SendQuickTextWhisper };
TEXT local_port_str				= { 0, 0, "", nullptr };
TEXT host_port_str				= { 0, 0, "", nullptr };
TEXT GamesLength				= { 0, 0, "", nullptr };
TEXT TCPAddress					= { 0, 0, "", nullptr};
TEXT OriginalText;

SLIDER SensitivityXSlider				= { 0, 16, 1, 5, 0, 0.0F };
SLIDER SensitivityYSlider				= { 0, 16, 1, 5, 0, 0.0F };
SLIDER WaterDetailSlider				= { 1, 2, 1, 2, 0, 0.0F, 0, 0, false, nullptr, SetWaterDetail };
SLIDER NumPrimaryPickupsSlider		= { 1, (MAX_PLAYERS*2), 1, 1, 0, 0.0F, 0, 0, false, nullptr, SetNumPrimaryPickups };
SLIDER PacketsSlider						= { 1, 100, 1, 5, 0, 0.0F };
SLIDER MyPacketsSlider						= { 1, 100, 1, 5, 0, 0.0F };
SLIDER NumOfPlayersSlider				= { 1, MAX_PLAYERS, 1, 1, 0, 0.0F };
SLIDER TimeLimit							= { 0, 30, 1, 0, 0, 0.0F };
SLIDER MyTimeLimit							= { 0, 30, 1, 0, 0, 0.0F };
SLIDER MaxPlayersSlider				= { 1, MAX_PLAYERS, 1, MAX_PLAYERS, 0, 0.0F };
SLIDER MaxKillsSlider						= { 0, 255, 1, 0, 0, 0.0F };
SLIDER GoalScoreSlider					= { 1, 10, 1, 5, 0, 0.0F };
SLIDER BountyBonusSlider				= { 1, 30, 1, 10, 0, 0.0F };
SLIDER CTFSlider							= { 0, CTF_MAX - 1, 1, CTF_STANDARD, -1, 0.0F, 0.0F, 0, false, CTF_Type };
SLIDER SfxSlider							= { 0, 10, 1, 10, 0, 0.0F };
SLIDER MusicSlider						= { 0, 10, 1, 10, 0, 0.0F };
SLIDER BikerSpeechSlider				= { 0, 10, 1, 8, 0, 0.0F };
SLIDER BikeCompSpeechSlider			= { 0, 10, 1, 8, 0, 0.0F };
SLIDER FlagSfxSlider						= { 0, 10, 1, 10, 0, 0.0F };
SLIDER WatchPlayerSelect				= { 0, MAX_PLAYERS+1, 1, 0, 0, 0.0F }; // which player's pov to watch
SLIDER TextScaleSlider				= { 0, 5, 1, 1, 0, 0.0F, 0.0F, 0, false, nullptr, nullptr, SetTextScale };

bool NoTeamSelect				= false;
bool Autoleveling				= true;
DebugView DebugViews;
VideoOptions VideoOpts;
bool ScreenSaving				= true;
bool TeamGame					= false;
bool BountyBonus;

bool	CanSelectBike[ MAXBIKETYPES ] =
{
	true,	// Borg,
	true,	// Beard,
	true,	// LaJay,
	true,	// Excop,
	true,	// Trucker,
	true,	// Foetoid,
	true,	// JapBird,
	true,	// Nutter,
	true,	// Rhesus,
	true,	// Joe,
	true,	// Shark,
	true,	// HK5,
	true,	// Nubia,
	true,	// Mofisto,
	true,	// Cerbero,
	true,	// Slick,
	true,	// FlyGirl,
};

#define BIKEFEATURESLIDER( VALUE1, VALUE2, VALUE3, VALUE4, VALUE5, VALUE6, VALUE7, VALUE8 ) \
	{ 0, 10, 1, (VALUE1), 0, 0.0F, 0.0F, 0, false },\
	{ 0, 10, 1, (VALUE2), 0, 0.0F, 0.0F, 0, false },\
	{ 0, 10, 1, (VALUE3), 0, 0.0F, 0.0F, 0, false },\
	{ 0, 10, 1, (VALUE4), 0, 0.0F, 0.0F, 0, false },\
	{ 0, 10, 1, (VALUE5), 0, 0.0F, 0.0F, 0, false },\
	{ 0, 10, 1, (VALUE6), 0, 0.0F, 0.0F, 0, false },\
	{ 0, 10, 1, (VALUE7), 0, 0.0F, 0.0F, 0, false },\
	{ 0, 10, 1, (VALUE8), 0, 0.0F, 0.0F, 0, false }

SLIDER BikeFeatureSlider[MAXBIKETYPES][8] = {
	{BIKEFEATURESLIDER(  4,	 5,	 6, 10,	 5,	5, 10, 10)},	// Lokasenna
	{BIKEFEATURESLIDER(  5,	 5,	 5, 10,	 5,	5, 10, 10)},    // Beard
	{BIKEFEATURESLIDER(  8,	 8,	 8, 10,	 3,	2, 10, 10)},    // L.A. Jay
	{BIKEFEATURESLIDER(  6,	 4,	 6, 10,	 6,	3, 10, 10)},	// Ex-Cop
	{BIKEFEATURESLIDER(  2,	 2,	 4, 10,	10,	5, 10, 10)},	// Rex Hardy
	{BIKEFEATURESLIDER(  5,	 4,	 4, 10,	 7,	5, 10, 10)},	// Foetoid
	{BIKEFEATURESLIDER(  5,	 5,	 4, 10,	 6,	5, 10, 10)},	// Nim Soo
	{BIKEFEATURESLIDER( 10,	 6,	 6, 10,	 1,	2, 10, 10)},	// Nutta
	{BIKEFEATURESLIDER(  2,	 2,	 4, 10,	 9,	5, 10, 10)},	// Sceptre
	{BIKEFEATURESLIDER(  5,	 9,	 6, 10,	 3,	3, 10, 10)},	// Jo
	{BIKEFEATURESLIDER( 10,	10,	10, 10,	 0,	0, 10, 10)},	// Cuvel Clark
	{BIKEFEATURESLIDER(  3,	 3,	 3, 10,	 8,	4, 10, 10)},	// HK-5
	{BIKEFEATURESLIDER(  6,	 8,	 6, 10,	 3,	4, 10, 10)},	// Nubia
	{BIKEFEATURESLIDER(  3,	 3,	 5, 10,	 5,	5, 10, 10)},	// Mofisto
	{BIKEFEATURESLIDER(  5,	 5,	 5, 10,	 5,	5, 10, 10)},	// Cerbero
	{BIKEFEATURESLIDER(  5,	 6,	 8, 10,	 6,	4, 10, 10)},	// Slick
	{BIKEFEATURESLIDER(  5,	 6,	 8, 10,	 6,	4, 10, 10)},	// flygirl
};

USERCONFIG	Config;

MENUSTATE MenuState			= MENUSTATE_Select;
MENUITEM *KeyItem				= nullptr;
MENUITEM *SliderItem			= nullptr;
MENUITEM *CurrentListItem	= nullptr;
MENUITEM *TextItem			= nullptr;
MENUITEM *PreListItem;
MENU *PreListMenu;

/*===================================================================
		Menus...
===================================================================*/

DEFKEY KDleft						= { &Config.left, 0 };
DEFKEY KDright					= { &Config.right, 0 };
DEFKEY KDup						= { &Config.up, 0 };
DEFKEY KDdown					= { &Config.down, 0 };
DEFKEY KDmove_left				= { &Config.move_left, 0 };
DEFKEY KDmove_right			= { &Config.move_right, 0 };
DEFKEY KDmove_up				= { &Config.move_up, 0 };
DEFKEY KDmove_down			= { &Config.move_down, 0 };
DEFKEY KDroll_left				= { &Config.roll_left, 0 };
DEFKEY KDroll_right				= { &Config.roll_right, 0 };
DEFKEY KDmove					= { &Config.move, 0 };
DEFKEY KDroll						= { &Config.roll, 0 };
DEFKEY KDmove_forward		= { &Config.move_forward, 0 };
DEFKEY KDmove_backward		= { &Config.move_backward, 0 };
DEFKEY KDturbo					= { &Config.turbo, 0 };
DEFKEY KDcruise_faster			= { &Config.cruise_faster, 0 };
DEFKEY KDcruise_slower		= { &Config.cruise_slower, 0 };
DEFKEY KDfire_primary			= { &Config.fire_primary, 0 };
DEFKEY KDfire_secondary		= { &Config.fire_secondary, 0 };
DEFKEY KDfire_mine				= { &Config.fire_mine, 0 };
DEFKEY KDdrop_primary			= { &Config.drop_primary, 0 };
DEFKEY KDdrop_secondary		= { &Config.drop_secondary, 0 };
DEFKEY KDdrop_shield			= { &Config.drop_shield, 0 };
DEFKEY KDdrop_ammo			= { &Config.drop_ammo, 0 };
DEFKEY KDselect_primary[]	= {
	{ &Config.select_primary[ PULSAR ], 0 },
	{ &Config.select_primary[ TROJAX ], 0 },
	{ &Config.select_primary[ PYROLITE_RIFLE ], 0 },
	{ &Config.select_primary[ TRANSPULSE_CANNON ], 0 },
	{ &Config.select_primary[ SUSS_GUN ], 0 },
	{ &Config.select_primary[ LASER ], 0 },
};
DEFKEY KDselect_next_primary		= { &Config.select_next_primary, 0 };
DEFKEY KDselect_prev_primary		= { &Config.select_prev_primary, 0 };
DEFKEY KDselect_next_secondary	= { &Config.select_next_secondary, 0 };
DEFKEY KDselect_prev_secondary	= { &Config.select_prev_secondary, 0 };
DEFKEY KDselect_secondary[] = {
	{ &Config.select_secondary[ MUGMISSILE ], 0 },
	{ &Config.select_secondary[ SOLARISMISSILE ], 0 },
	{ &Config.select_secondary[ THIEFMISSILE ], 0 },
	{ &Config.select_secondary[ SCATTERMISSILE ], 0 },
	{ &Config.select_secondary[ GRAVGONMISSILE ], 0 },
	{ &Config.select_secondary[ MULTIPLEMISSILE ], 0 },
	{ &Config.select_secondary[ TITANSTARMISSILE ], 0 },
	{ &Config.select_secondary[ PURGEMINE ], 0 },
	{ &Config.select_secondary[ PINEMINE ], 0 },
	{ &Config.select_secondary[ QUANTUMMINE ], 0 },
	{ &Config.select_secondary[ SPIDERMINE ], 0 },
};
DEFKEY KDsend_msg				= { &Config.send_msg, 0 };
DEFKEY KDheadlights				= { &Config.headlights, 0 };
DEFKEY KDfull_rearview			= { &Config.full_rear_view, 0 };
DEFKEY KDshow_messages		= { &Config.show_messages, 0 };
DEFKEY KDshow_stats			= { &Config.show_stats, 0 };
DEFKEY KDshow_networkinfo	= { &Config.show_networkinfo, 0 };


#define KDEF( PAGE, X, Y, LABEL, KEY )\
		{ (X) +-100, (Y),0, 0, 0, (LABEL), 0, 0, nullptr, (void *)(PAGE), nullptr, MenuItemDrawPageName, nullptr, 0 },\
		{ (X) + 208, (Y), 0, 0, 0, (LABEL), 0, 0, (void *)&(KEY), (void *)(PAGE), SelectKeyDef, DrawKeyDef, nullptr, 0 }


#define VDUKDEF( XMIN, YMIN, XMAX, YMAX, LABEL, KEY )\
		{ XMIN, YMIN, XMAX, YMAX, 0 , (LABEL), FONT_Small, TEXTFLAG_CentreY, nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0 },\
		{ XMAX + 3, YMIN, XMAX + 25, YMAX, 0, (LABEL), FONT_Small, TEXTFLAG_CheckForRefresh | TEXTFLAG_CentreY, (void *)&(KEY), nullptr, nullptr, DrawFlatMenuKeyNum, nullptr, 0 },\
		{ XMAX + 30, YMIN, XMAX + 120, YMAX, 0, (LABEL), FONT_Small, TEXTFLAG_CheckForRefresh | TEXTFLAG_ForceFit | TEXTFLAG_CentreY, (void *)&(KEY), nullptr, SelectFlatMenuKey, DrawFlatMenuKey, nullptr, 0 }


#define HELPKEY( X, Y, KEY, MSG )\
		{ (X), (Y), 0, 0, 0, (MSG), 0, 0, nullptr, (KEY), nullptr, DrawHelpKey, nullptr, 0 }

#define OLDMENUITEM( X, Y, STR, VAR, VAL, SELECTFUNC, DRAWFUNC )\
		{ (X), (Y), 0, 0, 0, (STR), 0, 0, (VAR), (VAL), (SELECTFUNC), (DRAWFUNC), nullptr, 0 }

#if defined(__3DS__)
/* Launch the touchscreen controls-remap menu from within the
 * in-game pause menu. Defined in controls_3ds.cpp — extern'd here
 * so the menu select callback can fire it directly. The remap UI
 * is modal: takes over the bottom screen, returns when the player
 * saves or cancels. */
static void SelectControlsRemap(MENUITEM *Item) {
	(void)Item;
	/* Just open the controls menu — leave the pause menu open
	 * underneath so the game stays paused. Our input hook's
	 * early-return suppresses input propagation, so the pause
	 * menu won't process A/B presses while controls menu is up. */
	controls_3ds_remap_menu();
}
#endif

MENU	MENU_NotYet = {
	(u_int8_t*)"Not Implemented Yet", nullptr, nullptr, nullptr, 0,
	{
		{ 200, 144, 0, 0, 0, (u_int8_t*)"Go Back", 0, 0, nullptr, nullptr, MenuItemBack, MenuItemDrawName, nullptr, 0 },
		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0, nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

MENU MENU_NEW_BetweenLevels = {
	(u_int8_t*)"", PrepareNextLevelStart, nullptr, nullptr, 0,
	{
		{  0,  0, 200,  20, 0, (u_int8_t*)"", FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY | TEXTFLAG_ForceFit, (void *)SelectedLevel, nullptr, nullptr, DrawFlatMenuName, nullptr, 0  },
		{ 36, 20, 164,  72, 0, (u_int8_t*)"", 0, 0, nullptr, nullptr, nullptr, LoadLevelPic, nullptr, 0 },
		{ 10, 80, 190, 155, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_ForceFit , (void *)SelectedLevelText, nullptr, nullptr, DrawFlatMenuName, nullptr, 0  },

		{ -1, -1,   0,   0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

char CrystalsFoundText[ 64 ];
char GoldBarsFoundText[ 64 ];
char SecretsFoundText[ 64 ];
char EnemiesKilledText[ 64 ];
char TimeTakenText[ 64 ];
char GameCompleteText[ 256 ];

const char *GameCompleteGotAllCrystalsSoFar		= LT_GameCompleteGotAllCrystalsSoFar		/* "well done, you got all the crystals. Take an extra life for the secret level. Find the crystal here for a special award."*/;
const char *GameCompleteWithCheating				= LT_GameCompleteWithCheating				/* "well, you completed the game but you cheated, didn't you. If you want to see the secret level and have a chance to get a special reward, you'll have to do it properly!"*/;

MENU MENU_NEW_SpecialMessage = {
	(u_int8_t*)"", nullptr, nullptr, nullptr, TITLE_TIMER_LowerHolopad,
	{
		{ 30,   0, 170, 150, 0, (u_int8_t*)"", FONT_Medium, TEXTFLAG_CentreYBunched,  (void *)&GameCompleteText, nullptr, nullptr, DrawFlatMenuName, nullptr, 0  },
		{  0, 150, 200, 170, 0, (u_int8_t*)LT_MENU_NEW_SpecialMessage0/*ok*/, FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY,  nullptr, nullptr, AfterSpecialMessage, DrawFlatMenuItem, nullptr, 0  },

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

MENU MENU_NEW_NumberOfSecretsEnemys = {
	(u_int8_t*)"", nullptr, nullptr, nullptr, TITLE_TIMER_LowerHolopad,
	{
		{ 30,   0, 170,  50, 0, (u_int8_t*)"", FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreYBunched,  (void *)&SecretsFoundText, nullptr, nullptr, DrawFlatMenuName, nullptr, 0  },
		{ 30,  50, 170, 100, 0, (u_int8_t*)"", FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreYBunched,  (void *)&EnemiesKilledText, nullptr, nullptr, DrawFlatMenuName, nullptr, 0  },
		{ 30, 100, 170, 150, 0, (u_int8_t*)"", FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreYBunched,  (void *)&TimeTakenText, nullptr, nullptr, DrawFlatMenuName, nullptr, 0  },
		{  0, 150, 200, 170, 0, (u_int8_t*)LT_MENU_NEW_NumberOfSecretsEnemys0/*ok*/, FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY,  nullptr, nullptr, NextLevelOrGameComplete, DrawFlatMenuItem, nullptr, 0  },

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

MENU MENU_NEW_NumberOfGoldBars = {
	(u_int8_t*)"", SelectGoldBarModel, nullptr, nullptr, TITLE_TIMER_InterLevelPan,
	{
		{ 30,   0, 170, 150, 0, (u_int8_t*)"", FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreYBunched,  (void *)&GoldBarsFoundText, nullptr, nullptr, DrawFlatMenuName, nullptr, 0  },
		{  0, 150, 200, 170, 0, (u_int8_t*)LT_MENU_NEW_NumberOfGoldBars0/*ok*/, FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY,  nullptr, &MENU_NEW_NumberOfSecretsEnemys, MenuChange, DrawFlatMenuItem, nullptr, 0  },

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

MENU MENU_NEW_NumberOfCrystals = {
	(u_int8_t*)"", InitCrystalsFoundText, nullptr, nullptr, TITLE_TIMER_InterLevelPan,
	{
		{ 30,   0, 170, 150, 0, (u_int8_t*)"", FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreYBunched,  (void *)&CrystalsFoundText, nullptr, nullptr, DrawFlatMenuName, nullptr, 0  },
		{  0, 150, 200, 170, 0, (u_int8_t*)LT_MENU_NEW_NumberOfCrystals0/*ok*/, FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY,  nullptr, &MENU_NEW_NumberOfGoldBars, MenuChange, DrawFlatMenuItem, nullptr, 0  },

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

/* select single player level */

MENU	MENU_NEW_StartSinglePlayer = {
	(u_int8_t*)"", InitSinglePlayerGame, nullptr, nullptr, TITLE_TIMER_NormalPanToRightVDU,
	{

		{  0,  0, 200, 20, 0,
			(u_int8_t*)LT_MENU_NEW_StartSinglePlayer0/*"single player Game"*/, FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY,
			nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0  },

		{ 0, 50, 200, 50, 0,
			(u_int8_t*)LT_MENU_NEW_StartSinglePlayer2/*"select level"*/, FONT_Medium, TEXTFLAG_CentreY | TEXTFLAG_CentreX,
			nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0 } ,

		{ 0, 90, 200, 50, 0,
			(u_int8_t*)"", /* level name */ FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY |
											TEXTFLAG_AutoSelect | TEXTFLAG_CheckForRefresh | TEXTFLAG_ForceFit,
			(void *)SelectedLevel, nullptr, InitLevelSelectVDU, DrawFlatMenuName, nullptr, 0 } ,

		{ 0, 200, 200, 50, 0,
			(u_int8_t*)LT_MENU_NEW_StartSinglePlayer1/*"start"*/, FONT_Large, TEXTFLAG_CentreX | TEXTFLAG_CentreY,
#ifdef __3DS__
			/* [3DS] Skip the between-levels briefing screen.
			 * On PC, pressing Start navigates to MENU_NEW_BetweenLevels via
			 * MenuChange, which plays the VDU camera fly-in animation and
			 * displays mission text before a 2-second hold.  On 3DS that
			 * animation produces a long black screen that makes the game feel
			 * broken/hung.  We jump directly to GoToNextLevel instead; mission
			 * briefing text is still readable in the level-select menus. */
			nullptr, nullptr, GoToNextLevel, DrawFlatMenuItem, nullptr, 0 } ,
#else
			nullptr, &MENU_NEW_BetweenLevels, MenuChange, DrawFlatMenuItem, nullptr, 0 } ,
#endif

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

MENU	MENU_NEW_Error = {
	(u_int8_t*)"", nullptr, nullptr, nullptr, 0,
	{
		{ 0,   0, 200, 150, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_BottomY | TEXTFLAG_CentreX | TEXTFLAG_CentreY, (void *)ErrorMessage, nullptr, nullptr, DrawFlatMenuName, nullptr, 0  },
		{ 0, 150, 200, 170, 0, (u_int8_t*)LT_MENU_NEW_Error0/*ok*/, FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY,  nullptr, nullptr, MenuItemBackFromError, DrawFlatMenuItem, nullptr, 0  },

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

/* The update menu lives on the VDU. While the camera is still on the discs
 * the green panel is sliding in, and the text must not be on screen yet:
 * MenuDraw draws the items of whichever menu is current whenever the camera
 * is NOT at a VDU (that is the disc menus' rule), so without this the
 * update menu's text would appear over the slide. The VDU path queues the
 * text when the panel lands (ProcessVduItems), and by then the camera is
 * at the VDU and these wrappers let it through. */
static void UpdateDrawFlatMenuName( MENUITEM *Item )
{
	if( CameraStatus != CAMERA_AtRightVDU && CameraStatus != CAMERA_AtLeftVDU )
		return;
	DrawFlatMenuName( Item );
}

static void UpdateDrawFlatMenuItem( MENUITEM *Item )
{
	if( CameraStatus != CAMERA_AtRightVDU && CameraStatus != CAMERA_AtLeftVDU )
		return;
	DrawFlatMenuItem( Item );
}

MENU	MENU_NEW_Update = {
	(u_int8_t*)"", UpdateMenuEntry, nullptr, nullptr, 0,
	{
		{ 0,   0, 200,  20, 0, (u_int8_t*)"", FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY | TEXTFLAG_ForceFit | TEXTFLAG_Instant | TEXTFLAG_CheckForRefresh | TEXTFLAG_FadeBrightness, (void *)UpdateTitleText, nullptr, nullptr, UpdateDrawFlatMenuName, nullptr, 0 },
		{ 0,  22, 200,  40, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_CentreX | TEXTFLAG_CentreY | TEXTFLAG_ForceFit | TEXTFLAG_Instant | TEXTFLAG_CheckForRefresh | TEXTFLAG_FadeBrightness, (void *)UpdateStatusText, nullptr, nullptr, UpdateDrawFlatMenuName, nullptr, 0 },
		{ 0,  62, 200,  88, 0, (u_int8_t*)UpdatePrimaryText, FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY | TEXTFLAG_ForceFit | TEXTFLAG_Instant | TEXTFLAG_CheckForRefresh | TEXTFLAG_FadeBrightness, nullptr, nullptr, UpdatePrimaryAction, UpdateDrawFlatMenuItem, nullptr, 0 },
		{ 0,  96, 200, 122, 0, (u_int8_t*)UpdateSecondaryText, FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY | TEXTFLAG_ForceFit | TEXTFLAG_Instant | TEXTFLAG_CheckForRefresh | TEXTFLAG_FadeBrightness, nullptr, nullptr, UpdateSecondaryAction, UpdateDrawFlatMenuItem, nullptr, 0 },
		{ 0, 132, 200, 166, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_CentreX | TEXTFLAG_CentreY | TEXTFLAG_ForceFit | TEXTFLAG_Instant | TEXTFLAG_CheckForRefresh | TEXTFLAG_FadeBrightness, (void *)UpdateDetailText, nullptr, nullptr, UpdateDrawFlatMenuName, nullptr, 0 },

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

MENU	MENU_NEW_Notify = {
	(u_int8_t*)"", nullptr, nullptr, nullptr, TITLE_TIMER_PanToLeftVDU,
	{
		{ 0,   0, 200, 150, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_BottomY | TEXTFLAG_CentreX | TEXTFLAG_CentreY, (void *)NotifyMessage, nullptr, nullptr, DrawFlatMenuName, nullptr, 0  },
		{ 0, 150, 200, 170, 0, (u_int8_t*)LT_MENU_NEW_Error0/*ok*/, FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY,  nullptr, nullptr, TitleReset, DrawFlatMenuItem, nullptr, 0  },

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};


MENU	MENU_NEW_GeneralLoading = {
	(u_int8_t*)"", nullptr, nullptr, nullptr, 0,
	{
		{ 0, 0, 200, 150, 0, (u_int8_t*)LT_MENU_NEW_GeneralLoading0/*loading..."*/, FONT_Medium, TEXTFLAG_BottomY | TEXTFLAG_CentreX | TEXTFLAG_CentreY, nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0  },

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

MENU	MENU_NEW_HostWaitingToStart = {
	(u_int8_t*)"", InitHostWaitingToStart, BailMultiplayerFrontEnd, UpdateSessions, TITLE_TIMER_PanToLeftVDU,
	{
		{   0,   0, 200,  10, 0, (u_int8_t*)LT_MENU_NEW_HostWaitingToStart0/*"waiting to start..."*/, FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY,  nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0  },
		{   5,  15,  55,  25, 0, (u_int8_t*)LT_MENU_NEW_HostWaitingToStart1/*"start"*/, FONT_Medium, TEXTFLAG_CentreY,  nullptr, &MENU_NEW_GeneralLoading, HostAboutToStart/*GoToSynchup*/, DrawFlatMenuItem, nullptr, 0  },
		{  60,  15, 200,  25, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_CheckForRefresh, (void *)HostAddressText, nullptr, nullptr, DrawFlatMenuName, nullptr, 0 },
		{   5,  27, 100,  37, SLIDER_Value, (u_int8_t*)LT_MENU_NEW_HostWaitingToStart3/*"Num of Players"*/, FONT_Small, TEXTFLAG_CentreY, &NumOfPlayersSlider, nullptr, nullptr, DrawFlatMenuSlider, nullptr, 0 },
		{   5,  40, 100, 125, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_SuppressHighlight | TEXTFLAG_ForceFit | TEXTFLAG_CentreY, &PlayersList, nullptr , nullptr , DrawFlatMenuList, nullptr, 0 } ,
		{   5, 112, 200, 119, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, (void *)TitleMessage[5], nullptr , nullptr , DrawFlatMenuName, nullptr, 0 } ,
		{   5, 119, 200, 126, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, (void *)TitleMessage[4], nullptr , nullptr , DrawFlatMenuName, nullptr, 0 } ,
		{   5, 126, 200, 133, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, (void *)TitleMessage[3], nullptr , nullptr , DrawFlatMenuName, nullptr, 0 } ,
		{   5, 133, 200, 140, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, (void *)TitleMessage[2], nullptr , nullptr , DrawFlatMenuName, nullptr, 0 } ,
		{   5, 140, 200, 147, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, (void *)TitleMessage[1], nullptr , nullptr , DrawFlatMenuName, nullptr, 0 } ,
		{   5, 147, 200, 154, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, (void *)TitleMessage[0], nullptr , nullptr , DrawFlatMenuName, nullptr, 0 } ,

		{   5, 160,  25, 160, 0, (u_int8_t*)LT_MENU_NEW_HostWaitingToStart4/*"msg:"*/, FONT_Small, TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, &TitlePlayerMessage, nullptr ,SelectFlatMenutext , DrawFlatMenuText, nullptr, 0 } ,

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

MENU	MENU_NEW_SelectLevel = {
	(u_int8_t*)"", LoadLevelText, KillLevelPic, nullptr, 0,
	{
		{  0,  0, 200,  20, 0, (u_int8_t*)"", FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY | TEXTFLAG_ForceFit, (void *)SelectedLevel, nullptr, nullptr, DrawFlatMenuName, nullptr, 0  },
		{ 30, 20, 168,  76, 0, (u_int8_t*)"", 0, 0, nullptr, nullptr, nullptr, LoadLevelPic, nullptr, 0 },
		{ 10, 84, 190, 155, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_ForceFit , (void *)SelectedLevelText, nullptr, nullptr, DrawFlatMenuName, nullptr, 0  },

		{ -1, -1, 0, 0, 0,(u_int8_t*)"", 0, 0, nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

MENUITEM SlowLevelSelectItem = { 0, 0, 0, 0, 0, (u_int8_t*)"", 0, 0, nullptr, &MENU_NEW_SelectLevel, nullptr, nullptr, nullptr, 0 };

MENU	MENU_NEW_ValidPickups_Second_Page = {
	(u_int8_t*)"", nullptr, nullptr, nullptr, TITLE_TIMER_PanToLeftVDU,
	{
		{  0,   0, 200,  20, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups0	/*"allowed pickups"*/,	FONT_Medium,	TEXTFLAG_CentreX | TEXTFLAG_CentreY,	nullptr,										nullptr,	nullptr,				DrawFlatMenuItem,	nullptr, 0 },

		{ 10,  28, 200,  36, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups24	/*"missiles"*/,			FONT_Small,		TEXTFLAG_CentreX | TEXTFLAG_CentreY,	nullptr,										nullptr,	nullptr,				DrawFlatMenuItem,	nullptr, 0 } ,

		{ 10,  44, 120,  52, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups6	/*mug*/,				FONT_Small,		TEXTFLAG_CentreY,						&MyPickupValid[ PICKUP_Mugs ],				nullptr,	SelectMultiToggle,	DrawFlatMenuToggle, nullptr, 0 } ,
		{ 10,  52, 120,  60, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups7	/*"solaris"*/,			FONT_Small,		TEXTFLAG_CentreY,						&MyPickupValid[ PICKUP_HeatseakerPickup ],	nullptr,	SelectMultiToggle,	DrawFlatMenuToggle, nullptr, 0 } ,
		{ 10,  60, 120,  68, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups8	/*"scatter"*/,			FONT_Small,		TEXTFLAG_CentreY,						&MyPickupValid[ PICKUP_Scatter ],			nullptr,	SelectMultiToggle,	DrawFlatMenuToggle, nullptr, 0 } ,
		{ 10,  68, 120,  76, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups9	/*"gravgon"*/,			FONT_Small,		TEXTFLAG_CentreY,						&MyPickupValid[ PICKUP_Gravgon ],			nullptr,	SelectMultiToggle,	DrawFlatMenuToggle, nullptr, 0 } ,
		{ 10,  76, 120,  84, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups10	/*"mfrl"*/,				FONT_Small,		TEXTFLAG_CentreY,						&MyPickupValid[ PICKUP_Launcher ],			nullptr,	SelectMultiToggle,	DrawFlatMenuToggle, nullptr, 0 } ,
		{ 10,  84, 120,  92, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups11	/*"titan"*/,			FONT_Small,		TEXTFLAG_CentreY,						&MyPickupValid[ PICKUP_TitanStar ],			nullptr,	SelectMultiToggle,	DrawFlatMenuToggle, nullptr, 0 } ,
		{ 10,  92, 120, 100, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups20	/*"thief missle"*/,		FONT_Small,		TEXTFLAG_CentreY,						&MyPickupValid[ PICKUP_Thief ],				nullptr,	SelectMultiToggle,	DrawFlatMenuToggle, nullptr, 0 } ,

		{ 10, 108, 200, 116, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups25	/*"mines"*/,			FONT_Small,		TEXTFLAG_CentreX | TEXTFLAG_CentreY,	nullptr,										nullptr,	nullptr,				DrawFlatMenuItem,	nullptr, 0 } ,

		{ 10, 124, 120, 132, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups12	/*"purge mine"*/,		FONT_Small,		TEXTFLAG_CentreY,						&MyPickupValid[ PICKUP_PurgePickup ],		nullptr,	SelectMultiToggle,	DrawFlatMenuToggle, nullptr, 0 } ,
		{ 10, 132, 120, 140, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups13	/*"pine mine"*/,		FONT_Small,		TEXTFLAG_CentreY,						&MyPickupValid[ PICKUP_PinePickup ],		nullptr,	SelectMultiToggle,	DrawFlatMenuToggle, nullptr, 0 } ,
		{ 10, 140, 120, 148, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups14	/*"quantum mine"*/,		FONT_Small,		TEXTFLAG_CentreY,						&MyPickupValid[ PICKUP_QuantumPickup ],		nullptr,	SelectMultiToggle,	DrawFlatMenuToggle, nullptr, 0 } ,
		{ 10, 148, 120, 156, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups21	/*"spider mine"*/,		FONT_Small,		TEXTFLAG_CentreY,						&MyPickupValid[ PICKUP_SpiderPod ],			nullptr,	SelectMultiToggle,	DrawFlatMenuToggle, nullptr, 0 } ,

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

MENU	MENU_NEW_ValidPickups = {
	(u_int8_t*)"", nullptr, nullptr, nullptr, TITLE_TIMER_PanToLeftVDU,
	{
		{  0,   0, 200,  20, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups0				/*"allowed pickups"*/,	FONT_Medium,	TEXTFLAG_CentreX | TEXTFLAG_CentreY,	nullptr,										nullptr,								nullptr,				DrawFlatMenuItem,	nullptr, 0 } ,

		{ 10,  28, 200,  36, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups22				/*"primary weapons"*/,	FONT_Small,		TEXTFLAG_CentreX | TEXTFLAG_CentreY,	nullptr,										nullptr,								nullptr,				DrawFlatMenuItem,	nullptr, 0 } ,
		{ 10,  44, 120,  52, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups1				/*"trojax"*/,			FONT_Small,		TEXTFLAG_CentreY,						&MyPickupValid[ PICKUP_Trojax ],				nullptr,								SelectMultiToggle,	DrawFlatMenuToggle, nullptr, 0 } ,
		{ 10,  52, 120,  60, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups2				/*"pyrolite"*/,			FONT_Small,		TEXTFLAG_CentreY,						&MyPickupValid[ PICKUP_Pyrolite ],			nullptr,								SelectMultiToggle,	DrawFlatMenuToggle, nullptr, 0 } ,
		{ 10,  60, 120,  68, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups3				/*"transpulse"*/,		FONT_Small,		TEXTFLAG_CentreY,						&MyPickupValid[ PICKUP_Transpulse ],			nullptr,								SelectMultiToggle,	DrawFlatMenuToggle, nullptr, 0 } ,
		{ 10,  68, 120,  76, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups4				/*"suss gun"*/,			FONT_Small,		TEXTFLAG_CentreY,						&MyPickupValid[ PICKUP_SussGun ],				nullptr,								SelectMultiToggle,	DrawFlatMenuToggle, nullptr, 0 } ,
		{ 10,  76, 120,  84, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups5				/*laser*/,				FONT_Small,		TEXTFLAG_CentreY,						&MyPickupValid[ PICKUP_Laser ],				nullptr,								SelectMultiToggle,	DrawFlatMenuToggle, nullptr, 0 } ,

		{ 10,  92, 200, 100, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups23				/*"power-ups"*/,		FONT_Small,		TEXTFLAG_CentreX | TEXTFLAG_CentreY,	nullptr,										nullptr,								nullptr,				DrawFlatMenuItem,	nullptr, 0 } ,
		{ 10, 108, 120, 116, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups15				/*"invulnerability"*/,	FONT_Small,		TEXTFLAG_CentreY,						&MyPickupValid[ PICKUP_Inv ],					nullptr,								SelectMultiToggle,	DrawFlatMenuToggle, nullptr, 0 } ,
		{ 10, 116, 120, 124, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups16				/*"nitro"*/,			FONT_Small,		TEXTFLAG_CentreY,						&MyPickupValid[ PICKUP_Nitro ],				nullptr,								SelectMultiToggle,	DrawFlatMenuToggle, nullptr, 0 } ,
		{ 10, 124, 120, 132, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups17				/*"stealth mantle"*/,	FONT_Small,		TEXTFLAG_CentreY,						&MyPickupValid[ PICKUP_Mantle ],				nullptr,								SelectMultiToggle,	DrawFlatMenuToggle, nullptr, 0 } ,
		{ 10, 132, 120, 140, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups18				/*"orbit pulsar"*/,		FONT_Small,		TEXTFLAG_CentreY,						&MyPickupValid[ PICKUP_Orb ],					nullptr,								SelectMultiToggle,	DrawFlatMenuToggle, nullptr, 0 } ,
		{ 10, 140, 120, 148, 0, (u_int8_t*)LT_MENU_NEW_ValidPickups19				/*"golden power pod"*/, FONT_Small,		TEXTFLAG_CentreY,						&MyPickupValid[ PICKUP_GoldenPowerPod ],		nullptr,								SelectMultiToggle,	DrawFlatMenuToggle, nullptr, 0 } ,

		{ 10, 156, 120, 164, 0, (u_int8_t*)LT_MENU_NEW_MoreMultiplayerOptions22	/*"next page"*/,		FONT_Small,		TEXTFLAG_CentreY,						nullptr,										&MENU_NEW_ValidPickups_Second_Page, MenuChange,			DrawFlatMenuItem,	nullptr, 0 } ,

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};


void GameTypeRefresh( int * /*i*/ )
{
	BountyBonusInterval = ( BountyBonus ) ? BountyBonusSlider.value : 0;
}

MENU MENU_NEW_GameType = {
	(u_int8_t*)"",nullptr,nullptr,GameTypeRefresh,TITLE_TIMER_PanToLeftVDU,
	{

		{   0,   0, 200,   0, 0,	(u_int8_t*)LT_MENU_NEW_CreateGame8  /*"game type"*/,				FONT_Medium,	TEXTFLAG_CentreX | TEXTFLAG_CentreY, nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0 } ,

		{  10,   8, 200,  16, 0,	(u_int8_t*)LT_MENU_NEW_CreateGame9	 /*"free for all"*/,			FONT_Small,		TEXTFLAG_CentreY,	&GameType,	(void *)GAME_Normal,		SelectFlatRadioButton,	DrawFlatRadioButton,	nullptr, 0 } ,
		{  10,  16, 200,  24, 0,	(u_int8_t*)LT_MENU_NEW_CreateGame10 /*"team game"*/,				FONT_Small,		TEXTFLAG_CentreY,	&GameType,	(void *)GAME_Team,			SelectFlatRadioButton,	DrawFlatRadioButton,	nullptr, 0 } ,
		{  10,  24, 200,  32, 0,	(u_int8_t*)LT_MENU_NEW_CreateGame11 /*"capture the flag"*/,		FONT_Small,		TEXTFLAG_CentreY,	&GameType,	(void *)GAME_CTF,			SelectFlatRadioButton,	DrawFlatRadioButton,	nullptr, 0 } ,
		{  10,  32, 200,  40, 0,	(u_int8_t*)LT_MENU_NEW_CreateGame12 /*"flag chase"*/,				FONT_Small,		TEXTFLAG_CentreY,	&GameType,	(void *)GAME_FlagChase,	SelectFlatRadioButton,	DrawFlatRadioButton,	nullptr, 0 } ,
		{  10,  40, 200,  48, 0,	(u_int8_t*)LT_MENU_NEW_CreateGame13 /*"bounty hunt"*/,				FONT_Small,		TEXTFLAG_CentreY,	&GameType,	(void *)GAME_BountyHunt,	SelectFlatRadioButton,	DrawFlatRadioButton,	nullptr, 0 } ,
		{  10,  48, 200,  56, 0,	(u_int8_t*)LT_MENU_NEW_CreateGame14 /*"Team bounty hunt"*/,		FONT_Small,		TEXTFLAG_CentreY,	&GameType,	(void *)GAME_TeamBountyHunt,	SelectFlatRadioButton,	DrawFlatRadioButton,	nullptr, 0 } ,

		{  10,  68, 200,  68, 0,			(u_int8_t*)"Game Type Options",												FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY,		nullptr,						nullptr,					nullptr,						DrawFlatMenuItem,		nullptr, 0 } ,

		{  10,  92, 120,  92, 0,			(u_int8_t*)LT_MENU_NEW_MoreMultiplayerOptions10 /* "Bounty bonus"           */, FONT_Small, TEXTFLAG_CentreY,							&BountyBonus,				nullptr,					SelectFlatMenuToggle,		DrawFlatMenuToggle,		nullptr, 0 } ,
		{  10, 100, 120, 100, SLIDER_Value,	(u_int8_t*)LT_MENU_NEW_MoreMultiplayerOptions12 /* "bounty bonus interval"  */, FONT_Small, TEXTFLAG_AutoSelect | TEXTFLAG_CentreY,	&BountyBonusSlider,			nullptr,					SelectSlider,				DrawFlatMenuSlider,		nullptr, 0 } ,
		{  10, 108, 120, 108, SLIDER_Value,	(u_int8_t*)LT_MENU_NEW_MoreMultiplayerOptions11 /* "flag capture score"     */, FONT_Small, TEXTFLAG_AutoSelect | TEXTFLAG_CentreY,	&GoalScoreSlider,			nullptr,					SelectSlider,				DrawFlatMenuSlider,		nullptr, 0 } ,
		{  10, 116, 120, 116, SLIDER_User,	(u_int8_t*)LT_MENU_NEW_MoreMultiplayerOptions13 /* "own flag rule"          */, FONT_Small, TEXTFLAG_AutoSelect | TEXTFLAG_CentreY,	&CTFSlider,					nullptr,					SelectSlider,				DrawFlatMenuSlider,		nullptr, 0 } ,
		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

MENU MENU_NEW_NetworkOptions = {
	(u_int8_t*)"", nullptr, nullptr, nullptr, TITLE_TIMER_PanToLeftVDU,
	{
		{  0, 16, 200, 16, 0,			(u_int8_t*)"Network Options",															FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY, nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0 } ,

		{ 10, 32,  85, 32, 0,			(u_int8_t*)LT_MENU_NEW_MoreMultiplayerOptions2/*"short packets"*/,						FONT_Small,	TEXTFLAG_CentreY,							&MyUseShortPackets,			nullptr,						SelectFlatMenuToggle,	DrawFlatMenuToggle,		nullptr, 0 } ,
		{ 10, 40,  85, 40, SLIDER_Value,(u_int8_t*)LT_MENU_NEW_MoreMultiplayerOptions4/*"packet rate"*/,						FONT_Small,	TEXTFLAG_AutoSelect | TEXTFLAG_CentreY,		&MyPacketsSlider,				nullptr,						SelectSlider,			DrawFlatMenuSlider,		nullptr, 0 } ,

		{ 10, 56,  85, 56, 0,			(u_int8_t*)LT_MENU_NEW_MoreMultiplayerOptions1a /*target collision perspective"*/,		FONT_Small, TEXTFLAG_CentreY,							&MyColPerspective,			(void *)COLPERS_Descent,	SelectFlatRadioButton,	DrawFlatRadioButton,	nullptr, 0 } ,
		{ 10, 64,  85, 64, 0,			(u_int8_t*)LT_MENU_NEW_MoreMultiplayerOptions2a /*"shooter collision perspective"*/,	FONT_Small, TEXTFLAG_CentreY,							&MyColPerspective,			(void *)COLPERS_Forsaken,	SelectFlatRadioButton,	DrawFlatRadioButton,	nullptr, 0 } ,

		{ 10, 78,  85, 78, 0,			(u_int8_t*)"enable tracker",															FONT_Small, TEXTFLAG_CentreY,							&NetCfg.tracker_enabled,			nullptr,						SelectFlatMenuToggle,	DrawFlatMenuToggle,		nullptr, 0 } ,

		{ 10, 88,  85, 88, 0,			(u_int8_t*)"local port",																FONT_Small,	TEXTFLAG_ForceFit | TEXTFLAG_CentreY,		&local_port_str,			nullptr,						SelectFlatMenutext,		DrawFlatMenuText,		nullptr, 0 } ,

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

/* create */
MENU	MENU_NEW_CreateGame = {

	(u_int8_t*)"",
	InitMultiplayerHostVDUPeerPeer,
	ExitMultiplayerHostVDUPeerPeer,
	RedrawMultiplayerHostVDUPeerPeer,
	TITLE_TIMER_PanToLeftVDU,

	{
		{   0,  15, 200,  15, 0,			(u_int8_t*)LT_MENU_NEW_CreateGame0  /*"Create Multiplayer Game"*/, FONT_Medium,	TEXTFLAG_CentreX | TEXTFLAG_CentreY,								nullptr,								nullptr,								nullptr,					DrawFlatMenuItem,		nullptr, 0 } ,
		{  10,  36,  90,  36, 0,			(u_int8_t*)LT_MENU_NEW_CreateGame1  /*"Start game"*/,				FONT_Small,		TEXTFLAG_CentreY,													nullptr,								&MENU_NEW_HostWaitingToStart,		StartAHostSession,		DrawFlatMenuItem,		nullptr, 0 } ,

		{  10,  51,  85,  51, 0,			(u_int8_t*)LT_MENU_NEW_CreateGame8  /*"game type"*/,				FONT_Small,		TEXTFLAG_CentreY,													nullptr,								&MENU_NEW_GameType,					MenuChange,				DrawFlatMenuItem,		nullptr, 0 } ,
		{  90,  51, 200,  51, 0,			(u_int8_t*)"",														FONT_Small,		TEXTFLAG_CentreY | TEXTFLAG_CheckForRefresh | TEXTFLAG_ForceFit,	(void *)GameTypeName,				nullptr,								nullptr,					DrawFlatMenuName,		nullptr, 0 } ,

		{  10,  59,  50,  59, 0,			(u_int8_t*)LT_MENU_NEW_CreateGame4  /*"level"*/,					FONT_Small,		TEXTFLAG_CentreY | TEXTFLAG_AutoSelect,								nullptr,								nullptr,								InitLevelSelectVDU,		DrawFlatMenuItem,		nullptr, 0 } ,
		{  90,  59, 200,  59, 0,			(u_int8_t*)"",														FONT_Small,		TEXTFLAG_CentreY | TEXTFLAG_CheckForRefresh | TEXTFLAG_ForceFit,	(void *)SelectedLevel,				nullptr,								nullptr,					DrawFlatMenuName,		nullptr, 0 } ,

		{  10,  75,  85,  75, SLIDER_Value, (u_int8_t*)LT_MENU_NEW_CreateGame5  /*"player limit"*/,			FONT_Small,		TEXTFLAG_CentreY | TEXTFLAG_AutoSelect,								&MaxPlayersSlider,					nullptr,								SelectSlider,			DrawFlatMenuSlider,		nullptr, 0 } ,
		{  10,  83,  85,  83, SLIDER_Value, (u_int8_t*)LT_MENU_NEW_CreateGame6  /*"score limit"*/,				FONT_Small,		TEXTFLAG_CentreY | TEXTFLAG_AutoSelect,								&MaxKillsSlider,					nullptr,								SelectSlider,			DrawFlatMenuSlider,		nullptr, 0 } ,
		{  10,  91,  85,  91, SLIDER_Time,	(u_int8_t*)LT_MENU_NEW_CreateGame7  /*"time limit"*/,				FONT_Small,		TEXTFLAG_CentreY | TEXTFLAG_AutoSelect,								&MyTimeLimit,						nullptr,								SelectSlider,			DrawFlatMenuSlider,		nullptr, 0 } ,

		{  10, 107,  85, 107, 0,			(u_int8_t*)"Reset Kills"            /*"Reset Kills"*/,				FONT_Small,		TEXTFLAG_CentreY,													&MyResetKillsPerLevel,				nullptr,								SelectFlatMenuToggle,	DrawFlatMenuToggle,		nullptr, 0 } ,
		{  10, 115,  85, 115, SLIDER_Value,	(u_int8_t*)LT_MENU_NEW_MoreMultiplayerOptions21/*"num weapons"	*/, FONT_Small,		TEXTFLAG_AutoSelect | TEXTFLAG_CentreY,								&NumPrimaryPickupsSlider,			nullptr,								SelectSlider,			DrawFlatMenuSlider,		nullptr, 0 } ,
		{  10, 124,  85, 124, 0,			(u_int8_t*)LT_MENU_NEW_MoreMultiplayerOptions20/*"randomize"   */, FONT_Small,		TEXTFLAG_CentreY,													&MyRandomPickups,					nullptr,								SelectFlatMenuToggle,	DrawFlatMenuToggle,		nullptr, 0 } ,

		{  10, 139, 180, 139, 0,			(u_int8_t*)LT_MENU_NEW_MoreMultiplayerOptions19/*"pickups" */,		FONT_Small,		TEXTFLAG_CentreY,													nullptr,								&MENU_NEW_ValidPickups,				MenuChange,				DrawFlatMenuItem,		nullptr, 0 } ,
		{  10, 147, 100, 147, 0,			(u_int8_t*)"Network Options",										FONT_Small,		TEXTFLAG_CentreY,													nullptr,								&MENU_NEW_NetworkOptions,			MenuChange,				DrawFlatMenuItem,		nullptr, 0 } ,

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};


MENU	MENU_NEW_PrimaryOrder = {
	(u_int8_t*)"", nullptr, StoreWeaponOrder, nullptr, 0,
	{
		{ 10, 0, 190, 35, 0, (u_int8_t*)LT_MENU_NEW_PrimaryOrder0 /*"primary weapon selection preferences"*/, FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY,  nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0  },
		{ 5, 50, 95, 180, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_CentreY  | TEXTFLAG_ForceFit,  &Config.primary_order, nullptr, nullptr, DrawPrimaryWeapons, nullptr, 0  },
		{ 5, 35, 95, 50, 0, (u_int8_t*)LT_MENU_NEW_PrimaryOrder1 /*"auto"*/, FONT_Medium, TEXTFLAG_CentreY ,  nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0  },
		{ 105, 35, 195, 50, 0, (u_int8_t*)LT_MENU_NEW_PrimaryOrder2 /*"manual"*/, FONT_Medium, TEXTFLAG_CentreY,  nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0  },

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

MENU	MENU_NEW_SecondaryOrder = {
	(u_int8_t*)"", nullptr, StoreWeaponOrder, nullptr, 0,
	{
		{ 10, 0, 190, 35, 0, (u_int8_t*)LT_MENU_NEW_SecondaryOrder0 /*"secondary weapon selection preferences"*/, FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY,  nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0  },
		{ 5, 50, 95, 180, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_CentreY | TEXTFLAG_ForceFit,  &Config.primary_order, nullptr, nullptr, DrawSecondaryWeapons, nullptr, 0  },
		{ 5, 35, 95, 50, 0, (u_int8_t*)LT_MENU_NEW_SecondaryOrder1 /*"auto"*/, FONT_Medium, TEXTFLAG_CentreY ,  nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0  },
		{ 105, 35, 195, 50, 0, (u_int8_t*)LT_MENU_NEW_SecondaryOrder2 /*"manual"*/, FONT_Medium, TEXTFLAG_CentreY,  nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0  },

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

MENU	MENU_NEW_SecondaryWeaponKeys = {
	(u_int8_t*)"", InitKeyDef, nullptr, nullptr, 0,
	{
		{ 0, 0, 200, 15, 0, (u_int8_t*)LT_MENU_NEW_SecondaryWeaponKeys0 /*"secondary weapon"*/, FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY,  nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0  },

		VDUKDEF( 3, 20, 89, 28, (u_int8_t*)LT_MENU_NEW_SecondaryWeaponKeys1 /*"fire secondary"*/, KDfire_secondary ),
		VDUKDEF( 3, 28, 89, 36, (u_int8_t*)LT_MENU_NEW_SecondaryWeaponKeys2 /*"drop mine"*/, KDfire_mine ),

		VDUKDEF( 3, 42, 89, 50, (u_int8_t*)LT_MENU_NEW_SecondaryWeaponKeys3 /*"mug missile"*/, KDselect_secondary[ MUGMISSILE ] ),
		VDUKDEF( 3, 50, 89, 58, (u_int8_t*)LT_MENU_NEW_SecondaryWeaponKeys4 /*"solaris missile"*/, KDselect_secondary[ SOLARISMISSILE ] ),
		VDUKDEF( 3, 58, 89, 66, (u_int8_t*)LT_MENU_NEW_SecondaryWeaponKeys5 /*"scatter missile"*/, KDselect_secondary[ SCATTERMISSILE ] ),
		VDUKDEF( 3, 66, 89, 74, (u_int8_t*)LT_MENU_NEW_SecondaryWeaponKeys6 /*"gravgon missile"*/, KDselect_secondary[ GRAVGONMISSILE ] ),
		VDUKDEF( 3, 74, 89, 82, (u_int8_t*)LT_MENU_NEW_SecondaryWeaponKeys7 /*"mfrl"*/, KDselect_secondary[ MULTIPLEMISSILE ] ),
		VDUKDEF( 3, 82, 89, 90, (u_int8_t*)LT_MENU_NEW_SecondaryWeaponKeys8 /*"Titan Missile"*/, KDselect_secondary[ TITANSTARMISSILE ] ),
		VDUKDEF( 3, 90, 89, 98, (u_int8_t*)LT_MENU_NEW_SecondaryWeaponKeys29 /*"Thief Missile"*/, KDselect_secondary[ THIEFMISSILE ] ),

		VDUKDEF( 3,  98, 89, 106, (u_int8_t*)LT_MENU_NEW_SecondaryWeaponKeys9 /*"purge mine"*/, KDselect_secondary[ PURGEMINE ] ),
		VDUKDEF( 3, 106, 89, 114, (u_int8_t*)LT_MENU_NEW_SecondaryWeaponKeys10 /*"pine mine"*/, KDselect_secondary[ PINEMINE ] ),
		VDUKDEF( 3, 114, 89, 122, (u_int8_t*)LT_MENU_NEW_SecondaryWeaponKeys11 /*"quantum mine"*/, KDselect_secondary[ QUANTUMMINE ] ),
		VDUKDEF( 3, 122, 89, 130, (u_int8_t*)LT_MENU_NEW_SecondaryWeaponKeys30 /*"spider mine"*/, KDselect_secondary[ SPIDERMINE ] ),

		VDUKDEF( 3, 136, 89, 144, (u_int8_t*)LT_MENU_NEW_SecondaryWeaponKeys12 /*"Next weapon"*/, KDselect_next_secondary ),
		VDUKDEF( 3, 144, 89, 152, (u_int8_t*)LT_MENU_NEW_SecondaryWeaponKeys13 /*"Prev weapon"*/, KDselect_prev_secondary ),

		VDUKDEF( 3, 158, 89, 166, (u_int8_t*)LT_MENU_NEW_SecondaryWeaponKeys14 /*"drop weapon"*/, KDdrop_secondary ),
		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

MENU	MENU_NEW_PrimaryWeaponKeys = {
	(u_int8_t*)"", InitKeyDef, nullptr, nullptr, 0,
	{
		{ 0, 0, 200, 15, 0, (u_int8_t*)LT_MENU_NEW_PrimaryWeaponKeys0 /*"primary weapon"*/, FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY,  nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0  },
		VDUKDEF( 3, 20, 89, 28, (u_int8_t*)LT_MENU_NEW_PrimaryWeaponKeys1 /*"fire primary"*/, KDfire_primary ),

		VDUKDEF( 3, 34, 89, 42, (u_int8_t*)LT_MENU_NEW_PrimaryWeaponKeys2 /*"pulsar"*/, KDselect_primary[ PULSAR ] ),
		VDUKDEF( 3, 42, 89, 50, (u_int8_t*)LT_MENU_NEW_PrimaryWeaponKeys3 /*"trojax"*/, KDselect_primary[ TROJAX ] ),
		VDUKDEF( 3, 50, 89, 58, (u_int8_t*)LT_MENU_NEW_PrimaryWeaponKeys4 /*"pyrolite"*/, KDselect_primary[ PYROLITE_RIFLE ] ),
		VDUKDEF( 3, 58, 89, 66, (u_int8_t*)LT_MENU_NEW_PrimaryWeaponKeys5 /*"transpulse"*/, KDselect_primary[ TRANSPULSE_CANNON ] ),
		VDUKDEF( 3, 66, 89, 74, (u_int8_t*)LT_MENU_NEW_PrimaryWeaponKeys6 /*"suss gun"*/, KDselect_primary[ SUSS_GUN ] ),
		VDUKDEF( 3, 74, 89, 82, (u_int8_t*)LT_MENU_NEW_PrimaryWeaponKeys7 /*"laser"*/, KDselect_primary[ LASER ] ),

		VDUKDEF( 3, 88, 89, 96, (u_int8_t*)LT_MENU_NEW_PrimaryWeaponKeys8 /*"Next weapon"*/, KDselect_next_primary ),
		VDUKDEF( 3, 96, 89, 104, (u_int8_t*)LT_MENU_NEW_PrimaryWeaponKeys9 /*"Prev weapon"*/, KDselect_prev_primary ),

		VDUKDEF( 3, 110, 89, 118, (u_int8_t*)LT_MENU_NEW_PrimaryWeaponKeys10 /*"drop weapon"*/, KDdrop_primary ),

		VDUKDEF( 3, 124, 89, 132, (u_int8_t*)LT_MENU_NEW_PrimaryWeaponKeys11 /*"send msg"*/, KDsend_msg ),
		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

MENU	MENU_NEW_Weapons = {
	(u_int8_t*)"", InitControls, ExitControls, nullptr, TITLE_TIMER_NormalPanToRightVDU,
	{
		{ 0, 0, 200, 20, 0, (u_int8_t*)LT_MENU_NEW_Weapons0 /*"weapons"*/, FONT_Large, TEXTFLAG_CentreX | TEXTFLAG_CentreY,  nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0  },
		{ 10, 45, 200, 65, 0, (u_int8_t*)LT_MENU_NEW_Weapons1 /*"primary weapon keys"*/, FONT_Small, TEXTFLAG_CentreY,  nullptr, &MENU_NEW_PrimaryWeaponKeys, MenuChange, DrawFlatMenuItem, nullptr, 0  },
		{ 10, 70, 200, 90, 0, (u_int8_t*)LT_MENU_NEW_Weapons2 /*"secondary weapon keys"*/, FONT_Small, TEXTFLAG_CentreY,  nullptr, &MENU_NEW_SecondaryWeaponKeys, MenuChange, DrawFlatMenuItem, nullptr, 0  },
		{ 10, 100, 200, 120, 0, (u_int8_t*)LT_MENU_NEW_Weapons3 /*"primary weapon preferences"*/, FONT_Small, TEXTFLAG_CentreY,  nullptr, &MENU_NEW_PrimaryOrder, MenuChange, DrawFlatMenuItem, nullptr, 0  },
		{ 10, 125, 200, 145, 0, (u_int8_t*)LT_MENU_NEW_Weapons4 /*"secondary weapon preferences"*/, FONT_Small, TEXTFLAG_CentreY,  nullptr, &MENU_NEW_SecondaryOrder, MenuChange, DrawFlatMenuItem, nullptr, 0  },

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

MENU	MENU_NEW_ConfigureKeyboard = {
	(u_int8_t*)"", InitKeyDef, nullptr, nullptr, 0,
	{
		{ 0, 0, 200, 15, 0, (u_int8_t*)LT_MENU_NEW_ConfigureKeyboard0 /*"movement controls"*/, FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY,  nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0  },

		VDUKDEF( 3, 15, 80, 23, (u_int8_t*)LT_MENU_NEW_ConfigureKeyboard1 /*"rotate left"*/, KDleft ),
		VDUKDEF( 3, 23, 80, 31, (u_int8_t*)LT_MENU_NEW_ConfigureKeyboard2 /*"rotate right"*/, KDright ),
		VDUKDEF( 3, 31, 80, 39, (u_int8_t*)LT_MENU_NEW_ConfigureKeyboard3  /*"rotate up"*/, KDup ),
		VDUKDEF( 3, 39, 80, 47, (u_int8_t*)LT_MENU_NEW_ConfigureKeyboard4 /*"rotate down"*/, KDdown ),

		VDUKDEF( 3, 50, 80, 58, (u_int8_t*)LT_MENU_NEW_ConfigureKeyboard5 /*"slide left"*/, KDmove_left ),
		VDUKDEF( 3, 58, 80, 66, (u_int8_t*)LT_MENU_NEW_ConfigureKeyboard6 /*"slide right"*/, KDmove_right ),
		VDUKDEF( 3, 66, 80, 74, (u_int8_t*)LT_MENU_NEW_ConfigureKeyboard7 /*"slide up"*/, KDmove_up ),
		VDUKDEF( 3, 74, 80, 82, (u_int8_t*)LT_MENU_NEW_ConfigureKeyboard8 /*"slide down"*/, KDmove_down ),

		VDUKDEF( 3, 85, 80, 93, (u_int8_t*)LT_MENU_NEW_ConfigureKeyboard9 /*"roll left"*/, KDroll_left ),
		VDUKDEF( 3, 93, 80, 101, (u_int8_t*)LT_MENU_NEW_ConfigureKeyboard10 /*"roll right"*/, KDroll_right ),

		VDUKDEF( 3, 104, 80, 112, (u_int8_t*)LT_MENU_NEW_ConfigureKeyboard11 /*"slide mode"*/, KDmove ),
		VDUKDEF( 3, 112, 80, 120, (u_int8_t*)LT_MENU_NEW_ConfigureKeyboard12 /*"roll mode"*/, KDroll ),

		VDUKDEF( 3, 123, 80, 131, (u_int8_t*)LT_MENU_NEW_ConfigureKeyboard13 /*"forward"*/, KDmove_forward ),
		VDUKDEF( 3, 131, 80, 139, (u_int8_t*)LT_MENU_NEW_ConfigureKeyboard14 /*"reverse"*/, KDmove_backward ),
		VDUKDEF( 3, 139, 80, 147, (u_int8_t*)LT_MENU_NEW_ConfigureKeyboard15 /*"nitro"*/, KDturbo ),

		VDUKDEF( 3, 150, 80, 158, (u_int8_t*)LT_MENU_NEW_ConfigureKeyboard16 /*"cruise faster"*/, KDcruise_faster ),
		VDUKDEF( 3, 158, 80, 166, (u_int8_t*)LT_MENU_NEW_ConfigureKeyboard17 /*"cruise slower"*/, KDcruise_slower ),
		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

MENU MENU_NEW_ConfigJoyAxis = {
	(u_int8_t*)"", InitJoystickAxisConfig, SetAxis, CheckJoyAxis, 0,
	{
		{ 0, 0, 200, 20, 0, (u_int8_t*)LT_MENU_NEW_ConfigJoyAxis0 /*"setup axis"*/, FONT_Large, TEXTFLAG_CentreX | TEXTFLAG_CentreY,  nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0  },

		{ 0, 0, 20 , 20, 0, (u_int8_t*)"", FONT_Large, TEXTFLAG_CentreX | TEXTFLAG_CentreY , &JoystickAxisList, nullptr, nullptr, DrawLeftArrow, nullptr, 0 } ,
		{ 180, 0, 200 , 20, 0, (u_int8_t*)"", FONT_Large, TEXTFLAG_CentreX | TEXTFLAG_CentreY , &JoystickAxisList, nullptr, nullptr, DrawRightArrow, nullptr, 0 } ,

		{ 5, 25, 85, 45, SLIDER_User, (u_int8_t*)LT_MENU_NEW_ConfigJoyAxis1 /*"select axis:"*/, FONT_Medium, TEXTFLAG_AutoSelect | TEXTFLAG_CentreY,
						&AxisSlider, nullptr, SelectSlider, DrawFlatMenuSlider, nullptr, 0  },

		{ 5, 50, 85, 65, SLIDER_User, (u_int8_t*)LT_MENU_NEW_ConfigJoyAxis2 /*"select action:"*/, FONT_Small, TEXTFLAG_AutoSelect | TEXTFLAG_CentreY | TEXTFLAG_ForceFit,
						&AxisActionSlider, nullptr, SelectSlider, DrawFlatMenuSlider, nullptr, 0  },

		{ 5, 70, 85, 80, 0, (u_int8_t*)LT_MENU_NEW_ConfigJoyAxis3 /*"invert axis"*/, FONT_Small, TEXTFLAG_CentreY, &AxisInvert, (void*)SetAxisInv, SelectFlatMenuToggle, DrawFlatMenuToggle, nullptr, 0  },

		{ 5, 85, 85, 95, 0, (u_int8_t*)LT_MENU_NEW_ConfigJoyAxis4 /*"sensitivity"*/, FONT_Small, TEXTFLAG_AutoSelect | TEXTFLAG_CentreY, &SensitivitySlider, (void*)SetAxisSensitivity, SelectSlider, DrawFlatMenuSlider, nullptr, 0  },

		{ 5, 100, 85, 110, 0, (u_int8_t*)LT_MENU_NEW_ConfigJoyAxis5 /*"deadzone"*/, FONT_Small, TEXTFLAG_AutoSelect | TEXTFLAG_CentreY, &DeadzoneSlider, (void*)SetAxisDeadzone, SelectSlider, DrawFlatMenuSlider, nullptr, 0  },

		{ 5, 115, 85, 125, 0, (u_int8_t*)LT_MENU_NEW_ConfigJoyAxis6 /*"fine control"*/, FONT_Small, TEXTFLAG_CentreY, &FineControl, (void*)SetAxisFineControl, SelectFlatMenuToggle, DrawFlatMenuToggle, nullptr, 0  },

		{ 0, 130, 200, 140, 0, (u_int8_t*)LT_MENU_NEW_ConfigJoyAxis7 /*"test:"*/, FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY,  nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0  },

		{ 5, 140, 100, 150, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_CentreY | TEXTFLAG_CheckForRefresh,  (void *)AxisExtremeLeftText, nullptr, nullptr, DrawFlatMenuName, nullptr, 0  },
		{ 100, 140, 195, 150, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_RightX | TEXTFLAG_CentreY | TEXTFLAG_CheckForRefresh,  (void *)AxisExtremeRightText, nullptr, nullptr, DrawFlatMenuName, nullptr, 0  },

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};


/* joystick */
MENU	MENU_NEW_SetupJoystick = {
	(u_int8_t*)"", InitJoystickList, ExitJoySetup, nullptr, 0,
	{

		/* title */
		{ 0, 0, 200, 20, 0, (u_int8_t*)LT_MENU_NEW_SetupJoystick0 /*"choose joystick"*/,
		FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY,  nullptr, nullptr, nullptr,
		DrawFlatMenuItem, nullptr, 0  },

		{ 10, 30, 200, 100, 0,
		(u_int8_t*)LT_MENU_NEW_SetupJoystick1 /*"joystick list"*/, FONT_Small,
		TEXTFLAG_SuppressHighlight | TEXTFLAG_CentreY | TEXTFLAG_ForceFit |
		TEXTFLAG_AutoSelect,
		&JoystickList, (void*)SelectConfigureAxisMenu, SelectList, DrawFlatMenuList, nullptr, 0  },

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}

};

MENUITEM AxisScreenItem = { 100, 110, 180, 130, 0, (u_int8_t*)LT_AxisScreenItem/*"configure Axis"*/, FONT_Small, TEXTFLAG_CentreX | TEXTFLAG_CentreY,  nullptr, &MENU_NEW_ConfigJoyAxis, MenuChange, DrawFlatMenuItem, nullptr, 0  };

MENU	MENU_NEW_SetupMouse = {
	(u_int8_t*)"", nullptr, ExitMouseSetup, nullptr, 0,
	{
		{ 10, 85, 100, 95, SLIDER_Sensitivity, (u_int8_t*)LT_MENU_NEW_SetupMouse0 /*"X sensitivity"*/, FONT_Small, TEXTFLAG_AutoSelect | TEXTFLAG_CentreY,  &SensitivityXSlider, nullptr, SelectSlider,	DrawFlatMenuSlider, nullptr, 0  },
		{ 10, 95, 100, 105, SLIDER_Sensitivity, (u_int8_t*)LT_MENU_NEW_SetupMouse1 /*"Y sensitivity"*/, FONT_Small, TEXTFLAG_AutoSelect | TEXTFLAG_CentreY,  &SensitivityYSlider, nullptr, SelectSlider,	DrawFlatMenuSlider, nullptr, 0  },
		{ 10, 115, 100, 125, 0, (u_int8_t*)LT_MENU_NEW_SetupMouse2 /*"invert x"*/, FONT_Small, TEXTFLAG_CentreY,  &Config.invert_turn, nullptr, SelectFlatMenuToggle, DrawFlatMenuToggle, nullptr, 0  },
		{ 10, 125, 100, 135, 0, (u_int8_t*)LT_MENU_NEW_SetupMouse3 /*"invert y"*/, FONT_Small, TEXTFLAG_CentreY,  &Config.invert_pitch, nullptr, SelectFlatMenuToggle, DrawFlatMenuToggle, nullptr, 0  },

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}

};

/* controls */
MENU	MENU_NEW_Controls = {
	(u_int8_t*)"", InitControls, ExitControls, nullptr, TITLE_TIMER_PanToLeftVDU,
	{


		{ 0, 0, 200, 20, 0, (u_int8_t*)LT_MENU_NEW_Controls0 /*"controls"*/, FONT_Large, TEXTFLAG_CentreX | TEXTFLAG_CentreY,  nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0  },

		{ 10, 30, 200, 40, 0, (u_int8_t*)LT_MENU_NEW_Controls1 /*"configure mouse"*/, FONT_Small, TEXTFLAG_CentreY, nullptr, &MENU_NEW_SetupMouse, MenuChange,	DrawFlatMenuItem, nullptr, 0  },

		{ 10, 45, 200, 55, 0, (u_int8_t*)LT_MENU_NEW_Controls2 /*"configure joystick"*/, FONT_Small, TEXTFLAG_CentreY, nullptr,
		  &MENU_NEW_SetupJoystick, MenuChange, DrawFlatMenuItem, nullptr, 0  },

		{ 10, 60, 200, 70, 0, (u_int8_t*)LT_MENU_NEW_Controls3 /*"configure keys and buttons"*/, FONT_Small, TEXTFLAG_CentreY, nullptr, &MENU_NEW_ConfigureKeyboard, MenuChange, DrawFlatMenuItem, nullptr, 0  },
		{ 10, 75, 100, 85, 0, (u_int8_t*)LT_MENU_NEW_Controls4 /*"autoleveling"*/, FONT_Small, TEXTFLAG_CentreY,  &Autoleveling, (void*)SetAutolevel, SelectFlatMenuToggle, DrawFlatMenuToggle, nullptr, 0  },
		{ 10, 90, 200, 100, 0, (u_int8_t*)LT_MENU_NEW_Controls5 /*"restore defaults"*/, FONT_Small, TEXTFLAG_CentreY,  nullptr, nullptr, RestoreDefaultControlSettings, DrawFlatMenuItem, nullptr, 0  },
		{ 10, 105, 200, 115, 0, (u_int8_t*)LT_MENU_NEW_Controls6 /*"back"*/, FONT_Small, TEXTFLAG_CentreY,  nullptr, nullptr, MenuItemBack, DrawFlatMenuItem, nullptr, 0  },

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

// Out-of-game menu
MENU	MENU_NEW_DetailLevels = {
	(u_int8_t*)"", nullptr, ExitDetailLevels, nullptr, 0,
	{
		{ 0, 10, 200, 10, 0, (u_int8_t*)LT_MENU_NEW_DetailLevels0/*"DETAIL LEVELS"*/, FONT_Large, TEXTFLAG_CentreX | TEXTFLAG_CentreY,  nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0  },

		{ 10, 40, 150, 40, 0, (u_int8_t*)"MATURE CONTENT", FONT_Small, TEXTFLAG_CentreY,  &MatureContent,	nullptr,	SelectMultiToggle,	DrawFlatMenuToggle, nullptr, 0 },
		{ 10, 56, 150, 56, 0, (u_int8_t*)LT_MENU_NEW_DetailLevels4/*"Team Info"*/, FONT_Small, TEXTFLAG_CentreY,		&HudOpts.ShowTeamInfo,			nullptr,	SelectFlatMenuToggle,	DrawFlatMenuToggle, nullptr, 0 },
		{ 10, 72, 95, 72, 0, (u_int8_t*)LT_MENU_NEW_DetailLevels8/*"Water Detail"*/, FONT_Small, TEXTFLAG_AutoSelect | TEXTFLAG_CentreY,		&WaterDetailSlider,		nullptr,	SelectSlider,	DrawFlatMenuSlider, nullptr, 0 },
		{ 10, 86, 150, 86, 0, (u_int8_t*)LT_MENU_NEW_DetailLevels14/*"Show Extra Info "*/, FONT_Small, TEXTFLAG_CentreY, &DebugViews.ShowInfo, nullptr, SelectFlatMenuToggle, DrawFlatMenuToggle, nullptr, 0 },
		{ 10, 102, 150, 102, 0, (u_int8_t*)LT_MENU_NEW_DetailLevels15/*"Show Weapon Kills"*/, FONT_Small, TEXTFLAG_CentreY, &HudOpts.ShowWeaponKills, nullptr, SelectFlatMenuToggle, DrawFlatMenuToggle, nullptr, 0 },
		{ 10, 150, 150, 150, 0, (u_int8_t*)LT_MENU_NEW_DetailLevels16/*"Back"*/, FONT_Small, TEXTFLAG_CentreY,		nullptr,		nullptr,	MenuItemBack, DrawFlatMenuItem, nullptr, 0 },
		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }

	}
};


MENU	MENU_NEW_ScreenRes = {
	(u_int8_t*)"Select Screen Mode" , MakeModeList , nullptr , nullptr, 0,
	{
		{ 0, 0, 200, 20, 0, (u_int8_t*)LT_MENU_NEW_ScreenRes0 /*"Choose From..."*/, FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY, nullptr, nullptr , nullptr , DrawFlatMenuItem, nullptr, 0 } ,
		{ 15, 30, 200, 150, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_SuppressHighlight | TEXTFLAG_ForceFit | TEXTFLAG_AutoSelect | TEXTFLAG_CentreY, &ModeList, (void*)NewMenuSelectMode , SelectList , DrawFlatMenuList, nullptr, 0 } ,
		{ 0, 155, 200, 165, 0, (u_int8_t*)LT_MENU_NEW_ScreenRes1 /*"press escape to go back"*/, FONT_Small, TEXTFLAG_CentreY | TEXTFLAG_CentreX, nullptr, nullptr , nullptr , DrawFlatMenuItem, nullptr, 0 } ,
		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};

const char *StereoColorSliderFunc( SLIDER *slider )
{
	switch( slider->value )
	{
	case ST_GREEN:
		return "green";
	case ST_BLUE:
		return "blue";
	case ST_CYAN:
		return "cyan";
	default:
		DebugPrintf( "Unknown stereo slider value: %d\n", slider->value );
		return nullptr;
	}
}

bool SetStereoColor( SLIDER *slider )
{
	DebugPrintf( "Setting stereo color to %d\n", slider->value );
	switch( slider->value )
	{
	case ST_GREEN:
	case ST_BLUE:
	case ST_CYAN:
		render_info.stereo_right_color = (stereo_right_color_t) slider->value;
		return true;
	default:
		DebugPrintf( "Unknown stereo slider value: %d\n", slider->value );
		return false;
	}
}

const char *StereoModeSliderFunc( SLIDER *slider )
{
	switch( slider->value )
	{
	case STEREO_MODE_COLOR:
		return "RED/BLUE";
	case STEREO_MODE_HALF_HEIGHT:
		return "HALF_HEIGHT";
	case STEREO_MODE_HALF_WIDTH:
		return "HALF_WIDTH";
	default:
		DebugPrintf( "Unknown stereo slider value: %d\n", slider->value );
		return nullptr;
	}
}

bool SetStereoMode( SLIDER *slider )
{
	DebugPrintf( "Setting stereo color to %d\n", slider->value );
	switch( slider->value )
	{
	case STEREO_MODE_COLOR:
	case STEREO_MODE_HALF_HEIGHT:
	case STEREO_MODE_HALF_WIDTH:
		render_info.stereo_mode = (stereo_mode_t) slider->value;
		return true;
	default:
		DebugPrintf( "Unknown stereo slider value: %d\n", slider->value );
		return false;
	}
}

SLIDER StereoColorSlider = {0, 2, 1, 2, 2, 0.0F, 0.0F, 0, true, StereoColorSliderFunc, SetStereoColor, nullptr };
SLIDER StereoModeSlider = {0, 2, 1, 2, 2, 0.0F, 0.0F, 0, true, StereoModeSliderFunc, SetStereoMode, nullptr };

#ifdef __3DS__
/* The two stereoscopic settings added for issue #6, both 3DS-only and both
 * shown under 3DS Visual Settings (the flat front-end menu and the old
 * in-game one). They decide how far apart the eyes are and where the screen
 * surface sits; the arithmetic itself is in rendering/stereo_style.h so it can
 * be tested without a console.
 *
 * StereoStyleSlider is the style: value 1 = Deep (the shipped look), value
 * 0 = Classic (the screen surface at half the focal distance, so more of the
 * world lies behind it and less stands out in front). It stores the Deep choice the way the config key
 * StereoDeep does, so the default value 1 is Deep.
 *
 * StereoDepthSlider is the depth, 0 (flat) to 10 (full, the shipped look).
 * Depth scales the eye separation only, so the screen surface does not move.
 *
 * Both write VideoOpts straight away, so the picture changes as the slider is
 * moved, and SetGamePrefs persists them when the menu is left. */
const char *StereoStyleSliderFunc( SLIDER *slider )
{
	return stereo_style_name( slider->value == 0 );
}

bool SetStereoStyle( SLIDER *slider )
{
	VideoOpts.g_stereo_classic = ( slider->value == 0 );
	return true;
}

bool SetStereoDepth( SLIDER *slider )
{
	VideoOpts.g_stereo_depth = stereo_depth_clamp( slider->value );
	/* Keep the slider itself inside the range it claims, in case a config value
	 * arrived out of bounds. */
	slider->value = VideoOpts.g_stereo_depth;
	return true;
}

SLIDER StereoStyleSlider = {0, 1, 1, 1, 1, 0.0F, 0.0F, 0, true, StereoStyleSliderFunc, SetStereoStyle, nullptr };
SLIDER StereoDepthSlider = {0, 10, 1, 10, 10, 0.0F, 0.0F, 0, true, nullptr, SetStereoDepth, nullptr };
#endif

MENU	MENU_NEW_VisualsStereo = {
	(u_int8_t*)"Stereo", nullptr, nullptr, nullptr, 0,
	{
		{  0,   0, 200,  20, 0,					(u_int8_t*)"stereo",											FONT_Large, TEXTFLAG_CentreX | TEXTFLAG_CentreY,	nullptr,			nullptr,						nullptr,					DrawFlatMenuItem,	nullptr, 0 },
		{ 20,  40, 150,  50, 0,					(u_int8_t*)"enable stereo",								FONT_Small, TEXTFLAG_CentreY,				&render_info.stereo_enabled,			nullptr,						SelectFlatMenuToggle,	DrawFlatMenuToggle,	nullptr, 0 },
		{ 20,  50, 150,  70, SLIDER_User,		(u_int8_t*)"stereo mode",								FONT_Small, TEXTFLAG_AutoSelect | TEXTFLAG_CentreY,				&StereoModeSlider,			nullptr,						SelectSlider,	DrawFlatMenuSlider,	nullptr, 0 },
		{ 20,  70, 150,  70, SLIDER_User,		(u_int8_t*)"right eye color",									FONT_Small, TEXTFLAG_AutoSelect | TEXTFLAG_CentreY,	&StereoColorSlider,	nullptr,					SelectSlider,			DrawFlatMenuSlider,			nullptr, 0 },
		{ 20, 140, 100, 150, 0,					(u_int8_t*)"back",												FONT_Small, TEXTFLAG_CentreY,						nullptr,			nullptr,						MenuItemBack,			DrawFlatMenuItem,	nullptr, 0 },
		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

/* The "800px Mode" row (issue #8) and the "2x AA" row live in both 3DS Visual
 * Settings menus below and use the standard toggle handlers — SelectToggle/DrawToggle
 * in the old in-game menu, SelectFlatMenuToggle/DrawFlatMenuToggle in the flat
 * front-end one. The two rows sit next to each other and are the last two before
 * "back" in each menu.
 *
 * Only the wide row is hardware-gated. 2x antialiasing is a display-transfer
 * downscale every 3DS model can do (Old 2DS included), so its row is always shown
 * and its setting is never forced off; if the doubled targets do not fit in VRAM the
 * renderer runs at 1x instead. The wide row's gating is what the rest of this
 * comment is about.
 * There is no custom gray/inert wrapper: on the one console that cannot drive the
 * top panel at 800 columns — the original Old 2DS (CFG_MODEL_2DS) — the row is not
 * shown at all. hide_unsupported_wide800_rows() (defined just after
 * MENU_3DS_Visuals) removes it from each menu's Item[] array before any menu is
 * drawn, so there is no grayed, blank, or selectable slot where it was.
 *
 * Every other 3DS-family model offers the row, New 2DS XL included; the check is
 * "not Old 2DS" (platform_wide_mode_supported) rather than a model list, so it stays
 * correct if libctru ever finds another exception. The same check is what
 * GetGamePrefs uses to force the loaded setting off, so the row's presence and the
 * loaded value always agree, and a config copied off a capable console cannot turn
 * wide mode on here. */
MENU	MENU_NEW_Visuals = {
	(u_int8_t*)"", nullptr, nullptr, nullptr, TITLE_TIMER_Visuals,
	{
		{  0,   0, 200,  20, 0,					(u_int8_t*)LT_MENU_NEW_Visuals0 /*"Visuals"*/,					FONT_Large, TEXTFLAG_CentreX | TEXTFLAG_CentreY,	nullptr,			nullptr,						nullptr,					DrawFlatMenuItem,	nullptr, 0 },
		{ 20,  40, 200,  50, 0,					(u_int8_t*)LT_MENU_NEW_Visuals1 /*"Change Detail Levels"*/,	FONT_Small, TEXTFLAG_CentreY,						nullptr,			&MENU_NEW_DetailLevels,		MenuChange,				DrawFlatMenuItem,	nullptr, 0 },
		{ 20,  60, 200,  70, 0,					(u_int8_t*)LT_MENU_NEW_Visuals2 /*"Change Screen Res"*/,		FONT_Small, TEXTFLAG_CentreY,						nullptr,			&MENU_NEW_ScreenRes,		MenuChange,				DrawFlatMenuItem,	nullptr, 0 },
		{ 20, 80,  50, 90, SLIDER_Percent,	(u_int8_t*)LT_MENU_NEW_Visuals4 /*"gamma"*/,					FONT_Small,	TEXTFLAG_AutoSelect | TEXTFLAG_CentreY, &GammaSlider,	nullptr,						SelectSlider,			DrawFlatMenuSlider, nullptr, 0 },

		{ 20, 100, 200, 100, 0,					(u_int8_t*)LT_MENU_InGame2  /*"Toggle Full Screen" */,			FONT_Small, TEXTFLAG_CentreY,						nullptr,			nullptr,						MenuGoFullScreen,		DrawFlatMenuItem,	nullptr, 0 },
		{ 20, 112, 150, 112, 0,					(u_int8_t*)"Vertical Sync (requires restart)",			FONT_Small, TEXTFLAG_CentreY,	&render_info.vsync,	(void*)NewMenuSelectMode,	SelectFlatMenuToggle, DrawFlatMenuToggle,		nullptr, 0 },
		{ 20, 124, 200, 124, 0,					(u_int8_t*)"anaglyph stereo 3d options",						FONT_Small, TEXTFLAG_CentreY,						nullptr,			&MENU_NEW_VisualsStereo,	MenuChange,				DrawFlatMenuItem,	nullptr, 0 },
		{ 20, 136, 150, 136, 0,					(u_int8_t*)"Tint Bike to Team Color",						FONT_Small, TEXTFLAG_CentreY,		&VideoOpts.TintBikeTeamColor,		nullptr,	SelectFlatMenuToggle,	DrawFlatMenuToggle,	nullptr, 0 },
		{ 20, 160, 100, 160, 0,					(u_int8_t*)LT_MENU_NEW_Visuals5 /*"back"*/,					FONT_Small, TEXTFLAG_CentreY,						nullptr,			nullptr,						MenuItemBack,			DrawFlatMenuItem,	nullptr, 0 },
		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

#ifdef __3DS__
MENU	MENU_NEW_3DS_Visuals = {
	(u_int8_t*)"", nullptr, (MenuFunc) SetGamePrefs, nullptr, TITLE_TIMER_Visuals,
	{
		{  0,   0, 200,  20, 0, (u_int8_t*)"3DS Visual Settings",	FONT_Large, TEXTFLAG_CentreX | TEXTFLAG_CentreY, nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0 },
		{ 20,  40, 150,  40, 0, (u_int8_t*)"Object shine",			FONT_Small, TEXTFLAG_CentreY, &VideoOpts.g_object_shine,      nullptr, SelectFlatMenuToggle, DrawFlatMenuToggle, nullptr, 0 },
		{ 20,  56, 150,  56, 0, (u_int8_t*)"Wall detail",			FONT_Small, TEXTFLAG_CentreY, &VideoOpts.g_wall_detail,       nullptr, SelectFlatMenuToggle, DrawFlatMenuToggle, nullptr, 0 },
		{ 20,  72, 150,  72, 0, (u_int8_t*)"Invert 3D depth",		FONT_Small, TEXTFLAG_CentreY, &VideoOpts.g_stereo_invert,     nullptr, SelectFlatMenuToggle, DrawFlatMenuToggle, nullptr, 0 },
		{ 20,  88, 150,  88, SLIDER_User, (u_int8_t*)"3D style",	FONT_Small, TEXTFLAG_AutoSelect | TEXTFLAG_CentreY, &StereoStyleSlider, nullptr, SelectSlider, DrawFlatMenuSlider, nullptr, 0 },
		{ 20, 104, 150, 104, SLIDER_Value, (u_int8_t*)"3D depth",	FONT_Small, TEXTFLAG_AutoSelect | TEXTFLAG_CentreY, &StereoDepthSlider, nullptr, SelectSlider, DrawFlatMenuSlider, nullptr, 0 },
		{ 20, 120, 150, 120, 0, (u_int8_t*)"2x AA",				FONT_Small, TEXTFLAG_CentreY, &VideoOpts.g_antialias,       nullptr, SelectFlatMenuToggle, DrawFlatMenuToggle, nullptr, 0 },
		{ 20, 136, 150, 136, 0, (u_int8_t*)"800px Mode",			FONT_Small, TEXTFLAG_CentreY, &VideoOpts.g_wide_800,        nullptr, SelectFlatMenuToggle, DrawFlatMenuToggle, nullptr, 0 },
		{ 20, 164, 100, 164, 0, (u_int8_t*)"back",					FONT_Small, TEXTFLAG_CentreY, nullptr, nullptr, MenuItemBack, DrawFlatMenuItem, nullptr, 0 },
		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};
#endif

MENU	MENU_NEW_JoinWaitingToStart = {
	(u_int8_t*)"" , InitHostWaitingToStart, BailMultiplayerFrontEnd , UpdateSessions, TITLE_TIMER_PanToLeftVDU,
	{

		{ 0, 0, 200, 10, 0, (u_int8_t*)LT_MENU_NEW_JoinWaitingToStart0 /*"waiting for host..."*/, FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY,  nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0  },
		{ 5, 27, 100, 37, SLIDER_Value, (u_int8_t*)LT_MENU_NEW_JoinWaitingToStart1 /*"Num of Players"*/, FONT_Small, TEXTFLAG_CentreY, &NumOfPlayersSlider, nullptr, nullptr, DrawFlatMenuSlider, nullptr, 0 },
		{ 5, 40, 100, 125, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_SuppressHighlight | TEXTFLAG_ForceFit | TEXTFLAG_CentreY , &PlayersList, nullptr , nullptr , DrawFlatMenuList, nullptr, 0 } ,

		{ 5, 126, 200, 133, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, (void *)TitleMessage[3], nullptr , nullptr , DrawFlatMenuName, nullptr, 0 } ,
		{ 5, 133, 200, 140, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, (void *)TitleMessage[2], nullptr , nullptr , DrawFlatMenuName, nullptr, 0 } ,
		{ 5, 140, 200, 147, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, (void *)TitleMessage[1], nullptr , nullptr , DrawFlatMenuName, nullptr, 0 } ,
		{ 5, 147, 200, 154, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, (void *)TitleMessage[0], nullptr , nullptr , DrawFlatMenuName, nullptr, 0 } ,
		{ 5, 155, 25, 162, 0, (u_int8_t*)LT_MENU_NEW_JoinWaitingToStart2 /*"msg:"*/, FONT_Small, TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, &TitlePlayerMessage, nullptr ,SelectFlatMenutext , DrawFlatMenuText, nullptr, 0 } ,

		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr, nullptr , nullptr, nullptr, 0 }
	}
};


/* The Join screen (MENU_NEW_Joining): one attempt to join the host typed on
 * MENU_NEW_ChooseConnectionToJoin, what it is doing and why it failed.
 *
 * JoiningEnter checks the three fields (host address, host port, local
 * port) and starts the attempt; JoiningExit (B / Escape, also during the
 * connect) abandons it and releases the network. CheckJoinStatus runs every
 * frame: it pumps the network and shows the stage -- connecting to the
 * host, connecting to the other players, waiting for a ship slot -- or the
 * reason the attempt failed, with A / Enter (or F1) to try again. A retry
 * tears the previous attempt down first (network_setup cleans up) and the
 * press that asked for it is consumed. Once the transport has joined, the
 * game takes over (STATUS_GetPlayerNum, then the host's MSG_INIT). */
namespace {

char join_failure[ 200 ] = "";		// why the attempt could not start; "" while it runs
px_timer_t join_timer;				// since the attempt started

#ifdef __3DS__
constexpr const char * JOIN_RETRY_PROMPT = "A: try again   B: back";
constexpr const char * JOIN_CANCEL_PROMPT = "B: cancel";
#else
constexpr const char * JOIN_RETRY_PROMPT = "Enter or F1: try again   Esc: back";
constexpr const char * JOIN_CANCEL_PROMPT = "Esc: cancel";
#endif

void join_start( void )
{
	network_return_t rv;

	join_failure[0] = 0;
	timer_clear( &join_timer );
	timer_run( &join_timer );		// start counting now

	// this means I need a ship number
	WhoIAm = UNASSIGNED_SHIP;

	// cleanup everything
	SetupNetworkGame();

	// set bike mode to normal
	SetBikeMods( 0 );

	// we are a joiner
	IsHost = false;

	// reset player list
	PlayersList.items = 0;
	PlayersList.top_item = 0;
	PlayersList.display_items = 16;
	PlayersList.selected_item = -1;

	rv = network_setup( &biker_name[0], NetCfg.local_port );
	if( rv != NETWORK_OK )
	{
		copy_string( join_failure, sizeof( join_failure ), NetworkSetupErrorText( rv, NetCfg.local_port ) );
		return;
	}

	// 1 = the connect is under way; anything else and it never started
	if( network_join( NetCfg.host_address, NetCfg.host_port ) != 1 )
	{
		snprintf( join_failure, sizeof( join_failure ), "\"%.60s\" is not an address that can be reached.", NetCfg.host_address );
		network_cleanup();
	}
}

} // namespace

void JoiningExit(MENU * /*Menu*/)
{
	network_cleanup();
}

void JoiningEnter(MENU * /*Menu*/)
{
	char address[ sizeof( NetCfg.host_address ) ];
	const char * a;
	size_t n;

	DebugPrintf("JoiningEnter\n");

	SetGamePrefs(); // save the last TCPAddress set

	// initialize levels
	if ( !InitLevels( MULTIPLAYER_LEVELS ) && !InitLevels( DEFAULT_LEVELS ) )
	{
		Msg( "No multiplayer levels" );
		PrintErrorMessage (LT_NoLevelsInstalled, 1, nullptr, ERROR_USE_MENUFUNCS );
		return;
	}

	// the host address, without surrounding blanks
	for( a = TCPAddress.text; *a == ' '; a++ ) {}
	copy_string( address, sizeof( address ), a );
	for( n = strlen( address ); n > 0 && address[ n - 1 ] == ' '; n-- )
		address[ n - 1 ] = 0;
	if( address[0] == 0 )
	{
		PrintErrorMessage( "Type the host's address first (host address).", 2, &MENU_NEW_ChooseConnectionToJoin, 0 );
		return;
	}
	if( !ParsePortText( host_port_str.text, &NetCfg.host_port ) )
	{
		PrintErrorMessage( "The host port must be a number from 1 to 65535.", 2, &MENU_NEW_ChooseConnectionToJoin, 0 );
		return;
	}
	if( !ParsePortText( local_port_str.text, &NetCfg.local_port ) )
	{
		PrintErrorMessage( "The local port must be a number from 1 to 65535.", 2, &MENU_NEW_ChooseConnectionToJoin, 0 );
		return;
	}
	copy_string( NetCfg.host_address, sizeof( NetCfg.host_address ), address );

	join_start();
}

char join_status_msg[255] = "";
char join_detail_msg[2][255] = { "", "" };
char show_f1[100] = "";

void update_join_status( const char * str )
{
	copy_string( join_status_msg, sizeof( join_status_msg ), str );
}

/* the two detail lines: text up to and including its first ". " on the
 * first line, the rest on the second (the VDU line is short) */
static void update_join_detail( const char * text )
{
	const char * split = strstr( text, ". " );
	if( split )
	{
		size_t n = (size_t)( split - text ) + 2;
		if( n > sizeof( join_detail_msg[0] ) - 1 )
			n = sizeof( join_detail_msg[0] ) - 1;
		memcpy( join_detail_msg[0], text, n );
		join_detail_msg[0][n] = 0;
		copy_string( join_detail_msg[1], sizeof( join_detail_msg[1] ), split + 2 );
	}
	else
	{
		copy_string( join_detail_msg[0], sizeof( join_detail_msg[0] ), text );
		join_detail_msg[1][0] = 0;
	}
}

void CheckJoinStatus( int * /*i*/ )
{
	char detail[ 255 ];
	bool failed = join_failure[0] != 0 ||
		network_state == NETWORK_DISCONNECTED || network_state == NETWORK_SYNCH_FAILED;

	// try again: the previous attempt is torn down first
	if( failed && ( input_buffer_find( SDLK_RETURN ) || input_buffer_find( SDLK_F1 ) ) )
	{
		input_buffer_reset();
		join_start();
	}

	// process network routines
	ReceiveGameMessages();

	if( join_failure[0] )
	{
		update_join_status( "Could not join" );
		update_join_detail( join_failure );
		copy_string( show_f1, sizeof( show_f1 ), JOIN_RETRY_PROMPT );
		return;
	}

	switch( network_state )
	{
		// at this point network_event will take over and change the screen
	case NETWORK_CONNECTED:
		update_join_status("Joined");
		update_join_detail( "Waiting for a ship slot from the host..." );
		copy_string( show_f1, sizeof( show_f1 ), "" );
		break;
	case NETWORK_SYNCHING:
		update_join_status("Connected");
		update_join_detail( "The host answered. Connecting to the other players..." );
		copy_string( show_f1, sizeof( show_f1 ), JOIN_CANCEL_PROMPT );
		break;
	case NETWORK_CONNECTING:
		update_join_status("Connecting...");
		snprintf( detail, sizeof( detail ), "Host %.60s port %d. Waiting %d s",
			NetCfg.host_address, NetCfg.host_port, (int) timer_peek( &join_timer ) );
		update_join_detail( detail );
		copy_string( show_f1, sizeof( show_f1 ), JOIN_CANCEL_PROMPT );
		break;
	case NETWORK_DISCONNECTED:
		update_join_status("No answer");
		snprintf( detail, sizeof( detail ), "from %.60s port %d. Check address, port, firewall.",
			NetCfg.host_address, NetCfg.host_port );
		update_join_detail( detail );
		copy_string( show_f1, sizeof( show_f1 ), JOIN_RETRY_PROMPT );
		break;
	case NETWORK_SYNCH_FAILED:
		update_join_status("Not joined");
		update_join_detail( "The host answered. Another player in the game did not." );
		copy_string( show_f1, sizeof( show_f1 ), JOIN_RETRY_PROMPT );
		break;
	}
}


MENU	MENU_NEW_Joining = {

		(u_int8_t*)"" , JoiningEnter, JoiningExit, CheckJoinStatus, TITLE_TIMER_PanToLeftVDU,
	{
		{ 0, 0, 200, 18, 0, (u_int8_t*)"", FONT_Medium, TEXTFLAG_CheckForRefresh | TEXTFLAG_CentreX | TEXTFLAG_CentreY, join_status_msg, nullptr , nullptr , DrawFlatMenuName, nullptr, 0 } ,

		// join in watch mode (add 'if host allows' later)
//		{ 10, 30, 200, 93, 0, NULL, FONT_Small, TEXTFLAG_CentreY, "YOOYYO TEST", NULL , SelectList , DrawFlatMenuName, NULL, 0 } ,

		{ 0, 20, 200, 28, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_CheckForRefresh | TEXTFLAG_CentreX | TEXTFLAG_ForceFit | TEXTFLAG_CentreY, &join_detail_msg[0], nullptr, nullptr, DrawFlatMenuName, nullptr, 0 } ,
		{ 0, 29, 200, 37, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_CheckForRefresh | TEXTFLAG_CentreX | TEXTFLAG_ForceFit | TEXTFLAG_CentreY, &join_detail_msg[1], nullptr, nullptr, DrawFlatMenuName, nullptr, 0 } ,
		{ 0, 42, 200, 50, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_CheckForRefresh | TEXTFLAG_CentreX | TEXTFLAG_ForceFit | TEXTFLAG_CentreY, &show_f1, nullptr, nullptr, DrawFlatMenuName, nullptr, 0 } ,

		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};

MENUITEM MENU_ITEM_JoinMultiplayer =
{ 0, 0, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, &MENU_NEW_Joining, MenuChange, nullptr, nullptr, 0  };

constexpr int MAX_GAME_LIST = 7;
constexpr int MAX_GAME_LENGTH = 100;

char GameName[MAX_GAME_LIST][MAX_GAME_LENGTH];
char GameList[MAX_GAME_LIST][MAX_GAME_LENGTH];

void UpdateGameList( void )
{
	int i;
	int length;

	games_update();

	length = games_length();
	snprintf(GamesLength.text, sizeof(GamesLength.text), "%d", length);

	for( i = 0; i < MAX_GAME_LIST; i++ )
	{
		// the game list starts at 1
		int x = i+1;

		// valid game
		if( i < length )
		{
			// set the game line
			snprintf(GameList[i], sizeof(GameList[i]),
						"%d. %s %s:%s", x, games_name_at(x), games_ip_at(x), games_port_at(x));

			// set the game name so we can find the index later
			copy_string( GameName[i], sizeof(GameName[i]), games_name_at(i+1) );
		}
		// empty out the game
		else
		{
			snprintf(GameList[i], sizeof(GameList[i]), "%d.", x);
			memset(GameName[i],0,sizeof(GameName[i]));
		}
	}
}

px_timer_t game_list_timer;

void Enter_ChooseConnectionToJoin( MENU * /*Menu*/ )
{
	timer_clear( &game_list_timer );
	UpdateGameList();
}

void Update_ChooseConnectionToJoin( int * /*z*/ )
{
	// check time passed
	if ( timer_peek( &game_list_timer ) < 2 ) return;
	timer_run( &game_list_timer );
	UpdateGameList();
}

MENU	MENU_NEW_ChooseConnectionToJoin = {
	(u_int8_t*)"", Enter_ChooseConnectionToJoin, nullptr, Update_ChooseConnectionToJoin, TITLE_TIMER_PanToLeftVDU,
	{
		{ 0, 10, 200, 10, 0, (u_int8_t*)"Join Multiplayer Game",	FONT_Medium,	TEXTFLAG_CentreX | TEXTFLAG_CentreY,	nullptr,				nullptr,	nullptr,						DrawFlatMenuItem,	nullptr, 0  },

		{ 5, 25, 60, 25, 0, (u_int8_t*)"connect",					FONT_Medium,	TEXTFLAG_CentreY,						nullptr,				nullptr,	SelectConnectionToJoin,		DrawFlatMenuItem,	nullptr, 0  },

		{ 5, 40, 60, 40, 0, (u_int8_t*)"host address:",			FONT_Small,		TEXTFLAG_ForceFit | TEXTFLAG_CentreY,	&TCPAddress,		nullptr,	SelectFlatMenutext,			DrawFlatMenuText,	nullptr, 0 } ,
		{ 5, 48, 60, 48, 0,	(u_int8_t*)"host port:",				FONT_Small,		TEXTFLAG_ForceFit | TEXTFLAG_CentreY,	&host_port_str,		nullptr,	SelectFlatMenutext,			DrawFlatMenuText,	nullptr, 0 } ,

		{ 5, 60, 60, 60, 0,	(u_int8_t*)"local port:",				FONT_Small,		TEXTFLAG_ForceFit | TEXTFLAG_CentreY,	&local_port_str,	nullptr,	SelectFlatMenutext,			DrawFlatMenuText,	nullptr, 0 } ,

		//

		{ 0, 75, 200, 75, 0, (u_int8_t*)"Public Game List",		FONT_Medium,	TEXTFLAG_CentreX | TEXTFLAG_CentreY,	nullptr,				nullptr,	nullptr,						DrawFlatMenuItem,	nullptr, 0 },
		{ 0, 83, 200, 83, 0, (u_int8_t*)"Select a game bellow to join", FONT_Small,TEXTFLAG_CentreX | TEXTFLAG_CentreY,	nullptr,				nullptr,	nullptr,						DrawFlatMenuItem,	nullptr, 0 } ,

		// number of games
		{ 5, 97, 60, 97, 0, (u_int8_t*)"Games Found:",			FONT_Small,		TEXTFLAG_CheckForRefresh | TEXTFLAG_CentreY,	&GamesLength,	nullptr,	nullptr,						DrawFlatMenuText,	nullptr, 0 } ,

		// list of games
		{ 5, 111, 200, 111, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_CheckForRefresh | TEXTFLAG_ForceFit | TEXTFLAG_CentreY, (void *)GameList[0], (void *)GameName[0], SelectConnectionToJoin, DrawFlatMenuName, nullptr, 0 } ,
		{ 5, 119, 200, 119, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_CheckForRefresh | TEXTFLAG_ForceFit | TEXTFLAG_CentreY, (void *)GameList[1], (void *)GameName[1], SelectConnectionToJoin, DrawFlatMenuName, nullptr, 0 } ,
		{ 5, 127, 200, 127, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_CheckForRefresh | TEXTFLAG_ForceFit | TEXTFLAG_CentreY, (void *)GameList[2], (void *)GameName[2], SelectConnectionToJoin, DrawFlatMenuName, nullptr, 0 } ,
		{ 5, 135, 200, 135, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_CheckForRefresh | TEXTFLAG_ForceFit | TEXTFLAG_CentreY, (void *)GameList[3], (void *)GameName[3], SelectConnectionToJoin, DrawFlatMenuName, nullptr, 0 } ,
		{ 5, 143, 200, 143, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_CheckForRefresh | TEXTFLAG_ForceFit | TEXTFLAG_CentreY, (void *)GameList[4], (void *)GameName[4], SelectConnectionToJoin, DrawFlatMenuName, nullptr, 0 } ,
		{ 5, 151, 200, 151, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_CheckForRefresh | TEXTFLAG_ForceFit | TEXTFLAG_CentreY, (void *)GameList[5], (void *)GameName[5], SelectConnectionToJoin, DrawFlatMenuName, nullptr, 0 } ,
		{ 5, 159, 200, 159, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_CheckForRefresh | TEXTFLAG_ForceFit | TEXTFLAG_CentreY, (void *)GameList[6], (void *)GameName[6], SelectConnectionToJoin, DrawFlatMenuName, nullptr, 0 } ,

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};


MENU	MENU_NEW_ChangeBike = {
	(u_int8_t*)"", InitBikeListVDU, KillBikeChar, nullptr, 0,
	{
		{ 0, 0, 200 , 20, 0, (u_int8_t*)"", FONT_Large, TEXTFLAG_CentreX | TEXTFLAG_CentreY , &bike_name, nullptr, nullptr, DrawFlatMenuName, nullptr, 0 } ,
		{ 15, 20, 135 , 128, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_ForceFit , &biker_text, nullptr, nullptr, DrawFlatMenuName, nullptr, 0 } ,

		{ 27, 130, 72 , 137, SLIDER_Bike, (u_int8_t*)LT_MENU_NEW_ChangeBike0 /*"speed"*/, FONT_Small, TEXTFLAG_CentreY , &SpeedFeat, nullptr, nullptr, DrawFlatMenuSlider, nullptr, 0 } ,
		{ 27, 137, 72 , 144, SLIDER_Bike, (u_int8_t*)LT_MENU_NEW_ChangeBike1 /*"accel"*/, FONT_Small, TEXTFLAG_CentreY , &AccelFeat, nullptr, nullptr, DrawFlatMenuSlider, nullptr, 0 } ,
		{ 65, 144, 110 , 151, SLIDER_Bike, (u_int8_t*)LT_MENU_NEW_ChangeBike2 /*"handling"*/, FONT_Small, TEXTFLAG_CentreY , &HandleFeat, nullptr, nullptr, DrawFlatMenuSlider, nullptr, 0 } ,

		{ 114, 130, 157 , 137, SLIDER_Bike, (u_int8_t*)LT_MENU_NEW_ChangeBike3 /*"shield"*/, FONT_Small, TEXTFLAG_CentreY , &ShieldFeat, nullptr, nullptr, DrawFlatMenuSlider, nullptr, 0 } ,
		{ 114, 137, 157 , 144, SLIDER_Bike, (u_int8_t*)LT_MENU_NEW_ChangeBike4 /*"hull"*/, FONT_Small, TEXTFLAG_CentreY , &HullFeat, nullptr, nullptr, DrawFlatMenuSlider, nullptr, 0 } ,

		{ 125 , 20, 200, 130, 0, (u_int8_t*)"" , FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY , nullptr, nullptr , nullptr , LoadBikeChar, nullptr, 0},

		{ -1, -1, 0, 0, 0,(u_int8_t*)"", 0, 0, nullptr, nullptr, nullptr, nullptr, nullptr, 0 }

	}
};

MENU	MENU_NEW_ChoosePlayer = {
	(u_int8_t*)"", InitVDUPilotMenu, KillBikeChar, nullptr, 0,
	{
		{ 0, 0, 200, 20, 0, (u_int8_t*)LT_MENU_NEW_ChoosePlayer0 /*"Choose Player"*/, FONT_Large, TEXTFLAG_CentreX | TEXTFLAG_CentreY, nullptr, nullptr , nullptr , DrawFlatMenuItem, nullptr, 0 } ,
		{ 125 , 130, 200, 150, 0, (u_int8_t*)"" , FONT_Small, TEXTFLAG_CentreX | TEXTFLAG_CentreY | TEXTFLAG_CheckForRefresh, &bike_name, nullptr , nullptr , DrawFlatMenuName, nullptr, 0},
		{ 15 , 30, 100, 150, 0, (u_int8_t*)LT_MENU_NEW_ChoosePlayer1 /*"list..."*/ , FONT_Small, TEXTFLAG_SuppressHighlight | TEXTFLAG_ForceFit | TEXTFLAG_CentreY , &PilotList, nullptr , nullptr , DrawFlatMenuList, nullptr, 0},

		{ 125 , 20, 200, 130, 0, (u_int8_t*)"" , FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY , nullptr, nullptr , nullptr , LoadBikeChar, nullptr, 0},

		{ -1, -1, 0, 0, 0,(u_int8_t*)"", 0, 0, nullptr, nullptr, nullptr, nullptr, nullptr, 0 }

	}
};

MENU	MENU_NEW_NewPlayer = {
	(u_int8_t*)"", InitPilotName, ExitBikerMenu, nullptr, TITLE_TIMER_PanToRightVDU,
	{
		{ 0, 0, 200, 20, 0, (u_int8_t*)LT_MENU_NEW_NewPlayer0 /*"Enter Player Name"*/, FONT_Medium, TEXTFLAG_ForceFit | TEXTFLAG_CentreX | TEXTFLAG_CentreY,  nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0  },

		{ 15 , 50, 15, 70, 0, (u_int8_t*)"" , FONT_Medium, TEXTFLAG_SuppressHighlight | TEXTFLAG_AutoSelect | TEXTFLAG_ForceFit | TEXTFLAG_CentreY , &PilotName, nullptr, SelectFlatMenutext, DrawFlatMenuText, nullptr, 0},

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

MENU MENU_NEW_ChangePlayerName = {
	(u_int8_t*)"", InitPilotReName, MoveConfigFile, nullptr, TITLE_TIMER_PanToRightVDU,
	{

		{ 0, 0, 200, 20, 0, (u_int8_t*)LT_MENU_NEW_ChangePlayerName0 /*"Enter new Name"*/, FONT_Medium, TEXTFLAG_ForceFit | TEXTFLAG_CentreX | TEXTFLAG_CentreY,  nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0  },

		{ 15 , 50, 15, 70, 0, (u_int8_t*)"" , FONT_Medium, TEXTFLAG_SuppressHighlight | TEXTFLAG_AutoSelect | TEXTFLAG_ForceFit | TEXTFLAG_CentreY , &PilotReName, nullptr, SelectFlatMenutext, DrawFlatMenuText, nullptr, 0},


		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

extern MENU	MENU_NEW_ChangeBikeComputer;

MENU	MENU_NEW_SelectBiker = {
	(u_int8_t*)"", NewInitBikeMenu, ExitBikerMenu, nullptr, TITLE_TIMER_PanToRightVDU,
	{
		{ 5 , 0, 195, 20, 0, (u_int8_t*)"" , FONT_Large, TEXTFLAG_ForceFit | TEXTFLAG_CentreX | TEXTFLAG_CentreY , (void *)biker_name, nullptr , nullptr , DrawFlatMenuName, nullptr, 0},
		{ 15 , 25, 85, 45, 0, (u_int8_t*)LT_MENU_NEW_SelectBiker0 /*"Choose Player"*/ , FONT_Small, TEXTFLAG_CentreY , nullptr, &MENU_NEW_ChoosePlayer , MenuChange , DrawFlatMenuItem, nullptr, 0},
		{ 15 , 45, 85, 65, 0, (u_int8_t*)LT_MENU_NEW_SelectBiker1 /*"New Player"*/ , FONT_Small, TEXTFLAG_CentreY , nullptr, &MENU_NEW_NewPlayer, MenuChange, DrawFlatMenuItem, nullptr, 0},
		{ 15 , 65, 85, 85, 0, (u_int8_t*)LT_MENU_NEW_SelectBiker2 /*"rename player"*/ , FONT_Small, TEXTFLAG_CentreY , nullptr, &MENU_NEW_ChangePlayerName , MenuChange , DrawFlatMenuItem, nullptr, 0},
		{ 15 , 85, 85, 105, 0, (u_int8_t*)LT_MENU_NEW_SelectBiker3 /*"Change Bike"*/ , FONT_Small, TEXTFLAG_CentreY , nullptr, &MENU_NEW_ChangeBike , MenuChange , DrawFlatMenuItem, nullptr, 0},
		{ 15 , 105, 85, 125, 0, (u_int8_t*)LT_MENU_NEW_SelectBiker4 /*"Change Bike computer"*/ , FONT_Small, TEXTFLAG_CentreY , nullptr, &MENU_NEW_ChangeBikeComputer , MenuChange , DrawFlatMenuItem, nullptr, 0},
		{ 15 , 125, 85, 145, 0, (u_int8_t*)LT_MENU_NEW_SelectBiker5 /*"Exit"*/ , FONT_Small, TEXTFLAG_CentreY , nullptr, nullptr , MenuItemBack , DrawFlatMenuItem, nullptr, 0},
		{ 125 , 130, 200, 150, 0, (u_int8_t*)"" , FONT_Small, TEXTFLAG_CentreX | TEXTFLAG_CentreY , &bike_name, nullptr , nullptr , DrawFlatMenuName, nullptr, 0},

		{ 125 , 20, 200, 130, 0, (u_int8_t*)"" , FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY , nullptr, nullptr , nullptr , LoadBikeChar, nullptr, 0},

		{ -1, -1, 0, 0, 0,  (u_int8_t*)"",0, 0, nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

MENUITEM BikeCharItem =
{ 125 , 20, 200, 130, 0, (u_int8_t*)"" , FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY , nullptr, nullptr , nullptr , LoadBikeChar, nullptr, 0};


int16_t InGameLoadGameLevelNum;
bool InGameLoadASinglePlayerGame( MENUITEM * Item )
{
	int16_t OldNewLevelNum;
	OldNewLevelNum = NewLevelNum;
	WhoIAm = 0;								// I was the first to join...
	NewLevelNum = -1;
	PreInGameLoad( Item );

	if( NewLevelNum == -1 )
	{
		NewLevelNum = OldNewLevelNum;
		return false;
	}
	InGameLoadGameLevelNum = NewLevelNum;
	NewLevelNum = OldNewLevelNum;

	Countdown.switch_off();
	MyGameStatus = STATUS_InGameLoadGameStartingSinglePlayer;
	return true;
}

MENU	MENU_LoadSavedGame = {
	(u_int8_t*)LT_MENU_LoadSavedGame0/*"Load Saved Game"*/, InitLoadSavedGameList, nullptr, nullptr, 0,
	{
		{ 100 , 128, 0, 0, 0, (u_int8_t*)LT_MENU_LoadSavedGame1/*"Choose From..."*/, 0, 0, &LoadSavedGameList, (void*)InGameLoadASinglePlayerGame, SelectList , DrawList, nullptr, 0 } ,
		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};

MENU	MENU_NEW_Sound = {
	(u_int8_t*)LT_MENU_NEW_Sound0 /*"sound"*/ , nullptr, ExitSoundMenu, SetSoundLevels, TITLE_TIMER_NormalPanToRightVDU,
	{
		{ 0,	0,		200,	20,	0, (u_int8_t*)LT_MENU_NEW_Sound1 /*"sound options"		*/, FONT_Medium,	TEXTFLAG_CentreX | TEXTFLAG_CentreY,		nullptr,								nullptr, nullptr,							DrawFlatMenuItem,		nullptr, 0 } ,
		{ 10,	40,	100,	50,	0, (u_int8_t*)LT_MENU_NEW_Sound2 /*"sfx volume"			*/, FONT_Small,		TEXTFLAG_AutoSelect | TEXTFLAG_CentreY,	&SfxSlider,						nullptr, SelectSlider,				DrawFlatMenuSlider,		nullptr, 0 } ,
		{ 10,	60,	100,	70,	0, (u_int8_t*)LT_MENU_NEW_Sound4 /*"bike engines"		*/, FONT_Small,		TEXTFLAG_CentreY,										&VideoOpts.BikeEnginesOn,				nullptr, SelectFlatMenuToggle,	DrawFlatMenuToggle,	nullptr, 0 } ,
		{ 0,	80,	200,	100,	0, (u_int8_t*)LT_MENU_NEW_Sound5 /*"speech options"	*/, FONT_Medium,	TEXTFLAG_CentreX | TEXTFLAG_CentreY,		nullptr,								nullptr, nullptr,							DrawFlatMenuItem,		nullptr, 0 } ,
		{ 10, 100,	100,	110,	0, (u_int8_t*)LT_MENU_NEW_Sound6 /*"biker speech"		*/, FONT_Small,		TEXTFLAG_AutoSelect | TEXTFLAG_CentreY,	&BikerSpeechSlider,			nullptr, SelectSlider,				DrawFlatMenuSlider,		nullptr, 0 } ,
		{ 10, 110,	100,	120,	0, (u_int8_t*)LT_MENU_NEW_Sound7 /*"bike computer"		*/, FONT_Small,		TEXTFLAG_AutoSelect | TEXTFLAG_CentreY,	&BikeCompSpeechSlider,	nullptr, SelectSlider,				DrawFlatMenuSlider,		nullptr, 0 } ,
		{ 10,	120,	100,	130,	0, (u_int8_t*)LT_MENU_NEW_Sound8 /*"flag sfx"				*/, FONT_Small,		TEXTFLAG_AutoSelect | TEXTFLAG_CentreY,	&FlagSfxSlider,					nullptr, SelectSlider,				DrawFlatMenuSlider,		nullptr, 0 } ,

		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};

MENU	MENU_NEW_InGameSound = {
	(u_int8_t*)LT_MENU_NEW_InGameSound0 /*"sound"*/ , nullptr, (MenuFunc) SetGamePrefs, SetSoundLevels, 0,
	{
		{ 200, 128				 , 0, 0, 0, (u_int8_t*)LT_MENU_NEW_InGameSound1 /*"sfx volume    "		*/, 0, 0, &SfxSlider,						nullptr,						SelectSlider,	DrawSlider,		nullptr, 0 },
		{ 200, 128 + (1*16)	 , 0, 0, 0, (u_int8_t*)LT_MENU_NEW_InGameSound2 /*"music volume  "		*/, 0, 0, &MusicSlider,					nullptr,						SelectSlider,	DrawSlider,		nullptr, 0 },
		{ 200, 128 + (2*16)	 , 0, 0, 0, (u_int8_t*)LT_MENU_NEW_InGameSound3 /*"bike engines  "		*/, 0, 0, &VideoOpts.BikeEnginesOn,				(void*)ToggleBikeEngines,	SelectToggle,	DrawToggle,	nullptr, 0 },
		{ 200, 128 + (3*16)  , 0, 0, 0, (u_int8_t*)LT_MENU_NEW_InGameSound4 /*"biker volume  "		*/, 0, 0, &BikerSpeechSlider,			nullptr,						SelectSlider,	DrawSlider,		nullptr, 0 },
		{ 200, 128 + (4*16)  , 0, 0, 0, (u_int8_t*)LT_MENU_NEW_InGameSound5 /*"bike computer "	*/, 0, 0, &BikeCompSpeechSlider,	nullptr,						SelectSlider,	DrawSlider,		nullptr, 0 },
		{ 200, 128 + (5*16)  , 0, 0, 0, (u_int8_t*)LT_MENU_NEW_InGameSound6 /*"flag sfx "				*/, 0, 0, &FlagSfxSlider,					nullptr,						SelectSlider,	DrawSlider,		nullptr, 0 },

		{	-1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};


constexpr int MAX_SAVEDGAME_INFO_LENGTH = 128;

char CurrentSavedGameLevel[ MAX_SAVEDGAME_INFO_LENGTH ];
char CurrentSavedGameDate[ MAX_SAVEDGAME_INFO_LENGTH ];
char CurrentSavedGameTimeLevelPlayed[ MAX_SAVEDGAME_INFO_LENGTH ];
char CurrentSavedGameEnemiesKilled[ MAX_SAVEDGAME_INFO_LENGTH ];

MENU	MENU_NEW_LoadGame = {
	(u_int8_t*)"" , InitTitleLoad , ExitTitleLoad, nullptr, 0,
	{
		{ 0,  0, 200,  30, 0, (u_int8_t*)"", FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY, &CurrentSavedGameLevel,           nullptr, nullptr, DrawFlatMenuName, nullptr, 0 },
		{ 0, 30, 200,  60, 0, (u_int8_t*)"", FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY, &CurrentSavedGameDate,            nullptr, nullptr, DrawFlatMenuName, nullptr, 0 },
		{ 0, 60, 200,  90, 0, (u_int8_t*)"", FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY, &CurrentSavedGameEnemiesKilled,   nullptr, nullptr, DrawFlatMenuName, nullptr, 0 },
		{ 0, 90, 200, 120, 0, (u_int8_t*)"", FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY, &CurrentSavedGameTimeLevelPlayed, nullptr, nullptr, DrawFlatMenuName, nullptr, 0 },

		{ 0,   120,  20, 170, 0, (u_int8_t*)"", FONT_Large, TEXTFLAG_CentreX | TEXTFLAG_CentreY , &LoadSavedGameList, nullptr, nullptr, DrawLeftArrow,  nullptr, 0 },
		{ 180, 120, 200, 170, 0, (u_int8_t*)"", FONT_Large, TEXTFLAG_CentreX | TEXTFLAG_CentreY , &LoadSavedGameList, nullptr, nullptr, DrawRightArrow, nullptr, 0 },

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};


MENU	MENU_NEW_RestoreGame = {
	(u_int8_t*)"", nullptr, nullptr, nullptr, TITLE_TIMER_PanToLeftVDU,
	{
		{ 0, 0, 200, 20, 0, (u_int8_t*)LT_MENU_NEW_RestoreGame0 /*"Restore Game"*/, FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY,  nullptr, nullptr, nullptr, DrawFlatMenuItem, nullptr, 0  },
		{ 5, 70, 100, 80, 0, (u_int8_t*)LT_MENU_NEW_RestoreGame3 /*"load game"*/, FONT_Small, TEXTFLAG_CentreX | TEXTFLAG_CentreY,  nullptr, &MENU_NEW_LoadGame, MenuChange, DrawFlatMenuItem, nullptr, 0  },

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0,  nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

MENU	MENU_NEW_Options = {
	(u_int8_t*)"", SetDiscStatus, nullptr, nullptr, TITLE_TIMER_ChooseDiscPan,
	{
		{ 0, TITLE_MODEL_Disc1, 0, 0, 5,(u_int8_t*)LT_MENU_NEW_Options0 /*"Options"*/, 0, 0, nullptr, nullptr, nullptr, nullptr, nullptr, 0 },
		{ 0, TITLE_MODEL_Disc2, 0, 0, 8, (u_int8_t*)LT_MENU_NEW_Options1 /*"Sound"*/, 0, 0, nullptr, &MENU_NEW_Sound, MenuChange, nullptr, nullptr, 0 },
#ifdef __3DS__
		{ 0, TITLE_MODEL_Disc3, 0, 0, 14, (u_int8_t*)"3DS Visual Settings", 0, 0, nullptr, &MENU_NEW_3DS_Visuals, MenuChange, nullptr, nullptr, 0 },
#else
		{ 0, TITLE_MODEL_Disc3, 0, 0, 14, (u_int8_t*)LT_MENU_NEW_Options2 /*"Visuals"*/, 0, 0, nullptr, &MENU_NEW_Visuals, MenuChange, nullptr, nullptr, 0 },
#endif
		{ 0, TITLE_MODEL_Disc4, 0, 0, 2, (u_int8_t*)LT_MENU_NEW_Options3 /*"back"*/, 0, 0, nullptr, nullptr, MenuItemBack, nullptr, nullptr, 0 },
		{ 0, TITLE_MODEL_Disc5, 0, 0, 2, (u_int8_t*)"blank", 0, 0, nullptr, nullptr, nullptr, nullptr, nullptr, 0 },
		{ 0, TITLE_MODEL_Disc6, 0, 0, 2, (u_int8_t*)"Blank", 0, 0, nullptr, nullptr, nullptr, nullptr, nullptr, 0 },

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0, nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

/* setup */
MENU	MENU_NEW_Setup = {
	(u_int8_t*)"", nullptr, nullptr, nullptr, TITLE_TIMER_ChooseDiscPan,
	{
		{ 0, TITLE_MODEL_Disc1, 0, 0, 4,(u_int8_t*)LT_MENU_NEW_Setup0 /*"Setup Biker"*/, 0, 0, nullptr, nullptr, nullptr, nullptr, nullptr, 0 },
		{ 0, TITLE_MODEL_Disc2, 0, 0, 6, (u_int8_t*)LT_MENU_NEW_Setup1 /*"Select Bike"*/, 0, 0, nullptr, &MENU_NEW_SelectBiker, MenuChange, nullptr, nullptr, 0 },
		{ 0, TITLE_MODEL_Disc3, 0, 0, 12, (u_int8_t*)LT_MENU_NEW_Setup2 /*"Controls"*/, 0, 0, nullptr, &MENU_NEW_Controls, MenuChange, nullptr, nullptr, 0 },
		{ 0, TITLE_MODEL_Disc4, 0, 0, 4, (u_int8_t*)LT_MENU_NEW_Setup3 /*"Weapons"*/, 0, 0, nullptr, &MENU_NEW_Weapons, MenuChange , nullptr, nullptr, 0 },
		{ 0, TITLE_MODEL_Disc5, 0, 0, 3, (u_int8_t*)"back"/*"back"*/, 0, 0, nullptr, nullptr, MenuItemBack, nullptr, nullptr, 0 },
		{ 0, TITLE_MODEL_Disc6, 0, 0, 2, (u_int8_t*)"Blank", 0, 0, nullptr, nullptr, nullptr, nullptr, nullptr, 0 },

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0, nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

/* battle */
MENU	MENU_NEW_Battle = {
	(u_int8_t*)"", InitBattleMenu, nullptr, nullptr, TITLE_TIMER_ChooseDiscPan,
	{
		{ 0, TITLE_MODEL_Disc1, 0, 0, 3, (u_int8_t*)LT_MENU_NEW_Battle0 /*"death match"*/, 0, 0, nullptr, nullptr, nullptr, nullptr, nullptr, 0 },
		{ 0, TITLE_MODEL_Disc2, 0, 0, 2, (u_int8_t*)LT_MENU_NEW_Battle1 /*"Create Game"*/, 0, 0, nullptr, &MENU_NEW_CreateGame, MenuChange, nullptr, nullptr, 0 },
		{ 0, TITLE_MODEL_Disc3, 0, 0, 2, (u_int8_t*)LT_MENU_NEW_Battle2 /*"Join Game"  */, 0, 0, nullptr, &MENU_NEW_ChooseConnectionToJoin, MenuChange, nullptr, nullptr, 0 },
		{ 0, TITLE_MODEL_Disc4, 0, 0, 3, (u_int8_t*)LT_MENU_NEW_Battle3 /*"back"       */, 0, 0, nullptr, nullptr, MenuItemBack, nullptr, nullptr, 0 },
		{ 0, TITLE_MODEL_Disc5, 0, 0, 2, (u_int8_t*)"Blank", 0, 0, nullptr, nullptr, nullptr, nullptr, nullptr, 0 },
		{ 0, TITLE_MODEL_Disc6, 0, 0, 2, (u_int8_t*)"Blank", 0, 0, nullptr, nullptr, nullptr, nullptr, nullptr, 0 },

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0, nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

/* single */
MENU	MENU_NEW_MissionMenu = {
	(u_int8_t*)"", InitDifficultyLevel, nullptr, nullptr, TITLE_TIMER_ChooseDiscPan,
	{
		{ 0, TITLE_MODEL_Disc1, 0, 0, 0,(u_int8_t*)LT_MENU_NEW_MissionMenu0 /*"single player"*/, 0, 0, nullptr, nullptr, nullptr, nullptr, nullptr, 0 },
		{ 0, TITLE_MODEL_Disc2, 0, 0, 4, (u_int8_t*)LT_MENU_NEW_MissionMenu1 /*"Start Game"*/, 0, 0, nullptr, &MENU_NEW_StartSinglePlayer, MenuChange, nullptr, nullptr, 0 },
		{ 0, TITLE_MODEL_Disc3, 0, 0, 6, (u_int8_t*)"", 0, TEXTFLAG_AutoSelect, nullptr, nullptr, DifficultySet, nullptr, nullptr, 0 },
		{ 0, TITLE_MODEL_Disc4, 0, 0, 2, (u_int8_t*)LT_MENU_NEW_MissionMenu2 /*"back"*/, 0, 0, nullptr, nullptr, MenuItemBack, nullptr, nullptr, 0 },
		{ 0, TITLE_MODEL_Disc5, 0, 0, 2, (u_int8_t*)"Blank", 0, 0, nullptr, nullptr, nullptr, nullptr, nullptr, 0 },
		{ 0, TITLE_MODEL_Disc6, 0, 0, 2, (u_int8_t*)"Blank", 0, 0, nullptr, nullptr, nullptr, nullptr, nullptr, 0 },

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0, nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};

/* main */
MENU	MENU_NEW_Start = {
	(u_int8_t*)"", InitStartMenu, nullptr, nullptr, TITLE_TIMER_ChooseDiscPan,
	{
		{ 0, TITLE_MODEL_Disc1, 0, 0, 1, (u_int8_t*)LT_MENU_NEW_Start1 /*"single player" */, 0, 0, nullptr, &MENU_NEW_MissionMenu, MenuChange, nullptr, nullptr, 0 },
		//{ 0, TITLE_MODEL_Disc1, 0, 0, 0, "CoOp",                                  0, 0, NULL, &MENU_NEW_CoOp,        MenuChange, NULL, NULL, 0 },
		{ 0, TITLE_MODEL_Disc2, 0, 0, 0, (u_int8_t*)LT_MENU_NEW_Start2 /*"death match"   */, 0, 0, nullptr, &MENU_NEW_Battle,      MenuChange, nullptr, nullptr, 0 },
		{ 0, TITLE_MODEL_Disc3, 0, 0, 0, (u_int8_t*)LT_MENU_NEW_Start3 /*"Setup Biker"   */, 0, 0, nullptr, &MENU_NEW_Setup,       MenuChange, nullptr, nullptr, 0 },
		{ 0, TITLE_MODEL_Disc4, 0, 0, 0, (u_int8_t*)LT_MENU_NEW_Start5 /*"load Game"     */, 0, 0, nullptr, &MENU_NEW_RestoreGame, MenuChange, nullptr, nullptr, 0 },
		{ 0, TITLE_MODEL_Disc5, 0, 0, 0, (u_int8_t*)LT_MENU_NEW_Start6 /*"Options"       */, 0, 0, nullptr, &MENU_NEW_Options,     MenuChange, nullptr, nullptr, 0 },
		{ 0, TITLE_MODEL_Disc6, 0, 0, 0, (u_int8_t*)LT_MENU_NEW_Start7 /*"Exit"          */, 0, 0, nullptr, nullptr,                  SelectQuit, nullptr, nullptr, 0 } ,

		{ -1, -1, 0, 0, 0, (u_int8_t*)"", 0, 0, nullptr, nullptr, nullptr, nullptr, nullptr, 0 }
	}
};


px_timer_t quick_text_timer;
bool quick_text_timer_initialized = false;
bool quick_text_timer_ok( void )
{
	if(!quick_text_timer_initialized)
	{
		timer_clear(&quick_text_timer);
		quick_text_timer_initialized = true;
		return true;
	}
	return timer_peek(&quick_text_timer) > 0.05f;
}
void InitQuickText( MENU * /*Menu*/ )
{
	if(!quick_text_timer_ok())
		MenuExit();
}
void QuitQuickText( MENU * /*Menu*/ )
{
	timer_run(&quick_text_timer);
}

MENU	MENU_QuickTextSend = {
	(u_int8_t*)"" , InitQuickText, QuitQuickText, nullptr, 0,
	{
		{ 48, 144, 0, 0, 0, (u_int8_t*)"Message: "/*"Message: "*/, 0, TEXTFLAG_AutoSelect, &QuickText, nullptr,  SelectText, DrawTextItem, nullptr, 0 } ,
		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};
MENU	MENU_QuickTextSendWhisper = {
	(u_int8_t*)"" , InitQuickText, nullptr, nullptr, 0,
	{
		{ 48, 144, 0, 0, 0, (u_int8_t*)LT_MENU_QuickTextSendWhisper0 /*"Whisper Message: "*/, 0, TEXTFLAG_AutoSelect, &QuickTextWhisper, nullptr,  SelectText, DrawTextItem, nullptr, 0 } ,
		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};


MENU	MENU_EditMacro1 = {
	(u_int8_t*)LT_MENU_EditMacro10 /*"Edit Message 1"*/ , nullptr, nullptr, nullptr, 0,
	{
		{ 48, 144, 0, 0, 0, (u_int8_t*)LT_MENU_EditMacro11 /*"Enter Message 1 "*/, 0, 0, &MacroText1, nullptr,  SelectText, DrawTextItem, nullptr, 0 } ,
		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};
MENU	MENU_EditMacro2 = {
	(u_int8_t*)LT_MENU_EditMacro20 /*"Edit Message 2"*/ , nullptr, nullptr, nullptr, 0,
	{
		{ 48, 144, 0, 0, 0, (u_int8_t*)LT_MENU_EditMacro21 /*"Enter Message 2 "*/, 0, 0, &MacroText2, nullptr,  SelectText, DrawTextItem, nullptr, 0 } ,
		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" ,0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};

MENU	MENU_EditMacro3 = {
	(u_int8_t*)LT_MENU_EditMacro30/*"Edit Message 1"*/ , nullptr, nullptr, nullptr, 0,
	{
		{ 100, 144, 0, 0, 0, (u_int8_t*)LT_MENU_EditMacro31/*"Enter Message 3 "*/, 0, 0, &MacroText3, nullptr,  SelectText, DrawTextItem, nullptr, 0 } ,
		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};


MENU	MENU_Team = {
	(u_int8_t*)"Select Teams" , InitTeamSelection , nullptr , nullptr, 0,
	{
		{ 200, 112, 0, 0, 0, (u_int8_t*)"Start", 0, 0, nullptr, &MENU_NotYet, TeamGoToSynchup , MenuItemDrawName, nullptr, 0 } ,
		{ 200, 128, 0, 0, 0, (u_int8_t*)"Red Team", 0, 0, &TeamList[0], nullptr , SelectList , DrawList, nullptr, 0 } ,
		{ 400, 128, 0, 0, 0, (u_int8_t*)"Green Team", 0, 0, &TeamList[1], nullptr , SelectList , DrawList, nullptr, 0 } ,
		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" ,0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};

MENU	MENU_NEW_Team = {

	(u_int8_t*)"" , InitTeamSelection , BailMultiplayerFrontEnd , DistributeTeamsToLists, TITLE_TIMER_PanToLeftVDU,
	{
		{ 0, 0, 200, 15, 0, (u_int8_t*)LT_MENU_NEW_Team0 /*"select teams"*/, FONT_Large, TEXTFLAG_CentreX | TEXTFLAG_CentreY, nullptr, nullptr , nullptr , DrawFlatMenuItem, nullptr, 0 } ,
		{ 0, 15, 200, 30, 0, (u_int8_t*)"", FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY, nullptr, nullptr, PlayerConfirm , DrawReadyButton, nullptr, 0 } ,
		{ 5, 30, 50, 40, 0, (u_int8_t*)LT_MENU_NEW_Team1 /*"Red"*/,  FONT_Small,TEXTFLAG_ForceFit | TEXTFLAG_CentreX | TEXTFLAG_CentreY | TEXTFLAG_TeamItem, &TeamList[0], &Team1 , SelectTeamList, DrawFlatMenuItem, nullptr, 0 } ,
		{ 53, 30, 98, 40, 0, (u_int8_t*)LT_MENU_NEW_Team2 /*"Green"*/,  FONT_Small,TEXTFLAG_ForceFit | TEXTFLAG_CentreX | TEXTFLAG_CentreY | TEXTFLAG_TeamItem, &TeamList[1], &Team2 , SelectTeamList, DrawFlatMenuItem, nullptr, 0 } ,
		{ 101, 30, 146, 40, 0, (u_int8_t*)LT_MENU_NEW_Team3 /*"Blue"*/,  FONT_Small,TEXTFLAG_ForceFit | TEXTFLAG_CentreX | TEXTFLAG_CentreY | TEXTFLAG_TeamItem, &TeamList[2], &Team3 , SelectTeamList, DrawFlatMenuItem, nullptr, 0 } ,
		{ 149, 30, 194, 40, 0, (u_int8_t*)LT_MENU_NEW_Team4 /*"Yellow"*/,  FONT_Small,TEXTFLAG_ForceFit | TEXTFLAG_CentreX | TEXTFLAG_CentreY | TEXTFLAG_TeamItem, &TeamList[3], &Team4 , SelectTeamList, DrawFlatMenuItem, nullptr, 0 } ,
		{ 5, 45, 50, 126, 0, (u_int8_t*)LT_MENU_NEW_Team5 /*"Red"*/,  FONT_Small, TEXTFLAG_Unselectable | TEXTFLAG_SuppressHighlight | TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, &TeamList[0], nullptr , SelectList, DrawFlatMenuList, nullptr, 0 } ,
		{ 53, 45, 98, 126, 0, (u_int8_t*)LT_MENU_NEW_Team6 /*"Green"*/,  FONT_Small, TEXTFLAG_Unselectable | TEXTFLAG_SuppressHighlight | TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, &TeamList[1], nullptr , SelectList, DrawFlatMenuList, nullptr, 0 } ,
		{ 101, 45, 146, 126, 0, (u_int8_t*)LT_MENU_NEW_Team7 /*"Blue"*/,  FONT_Small, TEXTFLAG_Unselectable | TEXTFLAG_SuppressHighlight | TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, &TeamList[2], nullptr , SelectList, DrawFlatMenuList, nullptr, 0 } ,
		{ 149, 45, 194, 126, 0, (u_int8_t*)LT_MENU_NEW_Team8 /*"Yellow"*/,  FONT_Small, TEXTFLAG_Unselectable | TEXTFLAG_SuppressHighlight | TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, &TeamList[3], nullptr , SelectList, DrawFlatMenuList, nullptr, 0 } ,

		{ 0, 116, 200, 126, 0, (u_int8_t*)LT_MENU_NEW_Team9 /*"waiting for team selection"*/, FONT_Small, TEXTFLAG_Instant | TEXTFLAG_CentreX | TEXTFLAG_CentreY | TEXTFLAG_Pulse, nullptr, nullptr , nullptr , DrawFlatMenuItem, nullptr, 0 } ,

		{ 5, 126, 200, 133, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, (void *)TitleMessage[3], nullptr , nullptr , DrawFlatMenuName, nullptr, 0 } ,
		{ 5, 133, 200, 140, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, (void *)TitleMessage[2], nullptr , nullptr , DrawFlatMenuName, nullptr, 0 } ,
		{ 5, 140, 200, 147, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, (void *)TitleMessage[1], nullptr , nullptr , DrawFlatMenuName, nullptr, 0 } ,
		{ 5, 147, 200, 154, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, (void *)TitleMessage[0], nullptr , nullptr , DrawFlatMenuName, nullptr, 0 } ,
		{ 5, 155, 25, 162, 0, (u_int8_t*)LT_MENU_NEW_Team10 /*"msg:"*/, FONT_Small, TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, &TitlePlayerMessage, nullptr ,SelectFlatMenutext , DrawFlatMenuText, nullptr, 0 } ,

		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" ,0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};

MENUITEM	NewTeamItem = { 0, 0, 0, 0, 0, (u_int8_t*)"GoingToDoTeamGame", 0, 0,	nullptr,	&MENU_NEW_Team,	MenuChange,	nullptr, nullptr, 0 };

MENU	MENU_NEW_WatchTeamSelect = {
	(u_int8_t*)"" , InitTeamSelection , BailMultiplayerFrontEnd , DistributeTeamsToLists, 0,
	{
		{ 0, 0, 200, 15, 0, (u_int8_t*)LT_MENU_NEW_WatchTeamSelect0 /*"select teams"*/, FONT_Large, TEXTFLAG_CentreX | TEXTFLAG_CentreY, nullptr, nullptr , nullptr , DrawFlatMenuItem, nullptr, 0 } ,
		{ 0, 15, 200, 30, 0, (u_int8_t*)"", FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY, nullptr, nullptr, PlayerConfirm , DrawReadyButton, nullptr, 0 } ,
		{ 5, 30, 50, 40, 0, (u_int8_t*)LT_MENU_NEW_WatchTeamSelect1 /*"Red"*/,  FONT_Small,TEXTFLAG_ForceFit | TEXTFLAG_CentreX | TEXTFLAG_CentreY | TEXTFLAG_TeamItem, &TeamList[0], &Team1 , SelectTeamList, DrawFlatMenuItem, nullptr, 0 } ,
		{ 53, 30, 98, 40, 0, (u_int8_t*)LT_MENU_NEW_WatchTeamSelect2 /*"Green"*/,  FONT_Small,TEXTFLAG_ForceFit | TEXTFLAG_CentreX | TEXTFLAG_CentreY | TEXTFLAG_TeamItem, &TeamList[1], &Team2 , SelectTeamList, DrawFlatMenuItem, nullptr, 0 } ,
		{ 101, 30, 146, 40, 0, (u_int8_t*)LT_MENU_NEW_WatchTeamSelect3 /*"Blue"*/,  FONT_Small,TEXTFLAG_ForceFit | TEXTFLAG_CentreX | TEXTFLAG_CentreY | TEXTFLAG_TeamItem, &TeamList[2], &Team3 , SelectTeamList, DrawFlatMenuItem, nullptr, 0 } ,
		{ 149, 30, 194, 40, 0, (u_int8_t*)LT_MENU_NEW_WatchTeamSelect4 /*"Yellow"*/,  FONT_Small,TEXTFLAG_ForceFit | TEXTFLAG_CentreX | TEXTFLAG_CentreY | TEXTFLAG_TeamItem, &TeamList[3], &Team4 , SelectTeamList, DrawFlatMenuItem, nullptr, 0 } ,
		{ 5, 45, 50, 126, 0, (u_int8_t*)LT_MENU_NEW_WatchTeamSelect5 /*"Red"*/,  FONT_Small, TEXTFLAG_Unselectable | TEXTFLAG_SuppressHighlight | TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, &TeamList[0], nullptr , SelectList, DrawFlatMenuList, nullptr, 0 } ,
		{ 53, 45, 98, 126, 0, (u_int8_t*)LT_MENU_NEW_WatchTeamSelect6 /*"Green"*/,  FONT_Small, TEXTFLAG_Unselectable | TEXTFLAG_SuppressHighlight | TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, &TeamList[1], nullptr , SelectList, DrawFlatMenuList, nullptr, 0 } ,
		{ 101, 45, 146, 126, 0, (u_int8_t*)LT_MENU_NEW_WatchTeamSelect7 /*"Blue"*/,  FONT_Small, TEXTFLAG_Unselectable | TEXTFLAG_SuppressHighlight | TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, &TeamList[2], nullptr , SelectList, DrawFlatMenuList, nullptr, 0 } ,
		{ 149, 45, 194, 126, 0, (u_int8_t*)LT_MENU_NEW_WatchTeamSelect8 /*"Yellow"*/,  FONT_Small, TEXTFLAG_Unselectable | TEXTFLAG_SuppressHighlight | TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, &TeamList[3], nullptr , SelectList, DrawFlatMenuList, nullptr, 0 } ,

		{ 0, 116, 200, 126, 0, (u_int8_t*)LT_MENU_NEW_WatchTeamSelect9 /*"waiting for team selection"*/, FONT_Small, TEXTFLAG_Instant | TEXTFLAG_CentreX | TEXTFLAG_CentreY | TEXTFLAG_Pulse, nullptr, nullptr , nullptr , DrawFlatMenuItem, nullptr, 0 } ,

		{ 5, 126, 200, 133, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, (void *)TitleMessage[3], nullptr , nullptr , DrawFlatMenuName, nullptr, 0 } ,
		{ 5, 133, 200, 140, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, (void *)TitleMessage[2], nullptr , nullptr , DrawFlatMenuName, nullptr, 0 } ,
		{ 5, 140, 200, 147, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, (void *)TitleMessage[1], nullptr , nullptr , DrawFlatMenuName, nullptr, 0 } ,
		{ 5, 147, 200, 154, 0, (u_int8_t*)"", FONT_Small, TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, (void *)TitleMessage[0], nullptr , nullptr , DrawFlatMenuName, nullptr, 0 } ,
		{ 5, 155, 25, 162, 0, (u_int8_t*)LT_MENU_NEW_WatchTeamSelect10 /*"msg:"*/, FONT_Small, TEXTFLAG_ForceFit | TEXTFLAG_CentreY | TEXTFLAG_Instant, &TitlePlayerMessage, nullptr ,SelectFlatMenutext , DrawFlatMenuText, nullptr, 0 } ,

		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" ,0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};


MENUITEM	TeamItem = { 0, 0, 0, 0, 0, (u_int8_t*)"GoingToDoTeamGame", 0, 0,	nullptr,	&MENU_Team,	MenuChange,		MenuItemDrawName, nullptr, 0 };

MENU	MENU_LevelSelect = {
	(u_int8_t*)LT_MENU_LevelSelect0 /*"Level Selection"*/ , InitInGameLevelSelect , ExitLevelSelect , nullptr, 0,
	{
		{ 200, 112, 0, 0, 0, (u_int8_t*)LT_MENU_LevelSelect1 /*"Ability To Change "*/, 0, 0, &IsHost, nullptr, nullptr, DrawToggle, nullptr, 0 },
		{ 200, 128, 0, 0, 0, (u_int8_t*)LT_MENU_LevelSelect2 /*"Level..."*/, 0, 0, &LevelList, nullptr , SelectList , DrawList, nullptr, 0 } ,
		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};


MENUITEM	NewJoinItem = { 0, 0, 0, 0, 0, (u_int8_t*)"GoingToJoinASession", 0, 0,	nullptr,	&MENU_NEW_JoinWaitingToStart,	MenuChange,		DrawFlatMenuItem, nullptr, 0 };


MENU	MENU_SaveGame = {
	(u_int8_t*)LT_MENU_SaveGame0 /*"Save Game"*/, InitLoadSavedGameList, nullptr, nullptr, 0,
	{
		{ 100 , 128, 0, 0, 0, (u_int8_t*)LT_MENU_SaveGame1 /*"Choose From..."*/, 0, 0, &LoadSavedGameList, (void*)InGameSaveASinglePlayerGame, SelectList , DrawList, nullptr, 0 } ,
		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};


MENU	MENU_Keyboard =
{
	(u_int8_t*)LT_MENU_Keyboard0 /*"Configure controls"*/, InitKeyDefPage, nullptr, nullptr, 0,
	{
		KDEF( 0, 200, 112, (u_int8_t*)LT_MENU_Keyboard1 /*"Rotate Left"*/, KDleft ),
		KDEF( 0, 200, 128, (u_int8_t*)LT_MENU_Keyboard2 /*"Rotate Right"*/, KDright ),
		KDEF( 0, 200, 144, (u_int8_t*)LT_MENU_Keyboard3 /*"Rotate Up"*/, KDup ),
		KDEF( 0, 200, 160, (u_int8_t*)LT_MENU_Keyboard4 /*"Rotate Down"*/, KDdown ),

		KDEF( 0, 200, 184, (u_int8_t*)LT_MENU_Keyboard5 /*"Slide Left"*/, KDmove_left ),
		KDEF( 0, 200, 200, (u_int8_t*)LT_MENU_Keyboard6 /*"Slide Right"*/, KDmove_right ),

		KDEF( 0, 200, 216, (u_int8_t*)LT_MENU_Keyboard7 /*"Slide Up"*/, KDmove_up ),
		KDEF( 0, 200, 232, (u_int8_t*)LT_MENU_Keyboard8 /*"Slide Down"*/, KDmove_down ),

		KDEF( 0, 200, 256, (u_int8_t*)LT_MENU_Keyboard9 /*"Roll Left"*/, KDroll_left ),
		KDEF( 0, 200, 272, (u_int8_t*)LT_MENU_Keyboard10 /*"Roll Right"*/, KDroll_right ),

		KDEF( 0, 200, 296, (u_int8_t*)LT_MENU_Keyboard11 /*"Slide Mode"*/, KDmove ),
		KDEF( 0, 200, 312, (u_int8_t*)LT_MENU_Keyboard12 /*"Roll Mode"*/, KDroll ),


		// 2nd page

		KDEF( 1, 200, 112, (u_int8_t*)LT_MENU_Keyboard13 /*"Forward"*/, KDmove_forward ),
		KDEF( 1, 200, 128, (u_int8_t*)LT_MENU_Keyboard14 /*"Reverse"*/, KDmove_backward ),
		KDEF( 1, 200, 144, (u_int8_t*)LT_MENU_Keyboard15 /*"Nitro"*/, KDturbo ),

		KDEF( 1, 200, 168, (u_int8_t*)LT_MENU_Keyboard16 /*"Speed Up"*/, KDcruise_faster ),
		KDEF( 1, 200, 184, (u_int8_t*)LT_MENU_Keyboard17 /*"Slow Down"*/, KDcruise_slower ),

		KDEF( 1, 200, 208, (u_int8_t*)LT_MENU_Keyboard18 /*"Fire Prim"*/, KDfire_primary ),
		KDEF( 1, 200, 224, (u_int8_t*)LT_MENU_Keyboard19 /*"Fire Sec"*/, KDfire_secondary ),
		KDEF( 1, 200, 240, (u_int8_t*)LT_MENU_Keyboard20 /*"Drop Mine"*/, KDfire_mine ),
		KDEF( 1, 200, 264, (u_int8_t*)LT_MENU_Keyboard21 /*"Drop Prim"*/, KDdrop_primary ),
		KDEF( 1, 200, 280, (u_int8_t*)LT_MENU_Keyboard22 /*"Drop Sec"*/, KDdrop_secondary ),
		KDEF( 1, 200, 296, (u_int8_t*)LT_MENU_Keyboard23 /*"Drop Shield"*/, KDdrop_shield ),
		KDEF( 1, 200, 312, (u_int8_t*)LT_MENU_Keyboard24 /*"Drop Ammo"*/, KDdrop_ammo ),

		// 3rd page

		KDEF( 2, 200, 112,(u_int8_t*)LT_MENU_Keyboard25 /*"Pulsar"*/, KDselect_primary[ PULSAR ] ),
		KDEF( 2, 200, 128,(u_int8_t*)LT_MENU_Keyboard26 /*"Trojax"*/, KDselect_primary[ TROJAX ] ),
		KDEF( 2, 200, 144,(u_int8_t*)LT_MENU_Keyboard27 /*"Pyrolite"*/, KDselect_primary[ PYROLITE_RIFLE ] ),
		KDEF( 2, 200, 160,(u_int8_t*)LT_MENU_Keyboard28 /*"Transpulse"*/, KDselect_primary[ TRANSPULSE_CANNON ] ),
		KDEF( 2, 200, 176,(u_int8_t*)LT_MENU_Keyboard29 /*"Suss Gun"*/, KDselect_primary[ SUSS_GUN ] ),
		KDEF( 2, 200, 192,(u_int8_t*)LT_MENU_Keyboard30 /*"Beam Laser"*/, KDselect_primary[ LASER ] ),
		KDEF( 2, 200, 216,(u_int8_t*)LT_MENU_Keyboard31 /*"Next Prim"*/, KDselect_next_primary ),
		KDEF( 2, 200, 232,(u_int8_t*)LT_MENU_Keyboard32 /*"Prev Prim"*/, KDselect_prev_primary ),
		KDEF( 2, 200, 256,(u_int8_t*)LT_MENU_Keyboard33 /*"Next Sec"*/, KDselect_next_secondary ),
		KDEF( 2, 200, 272,(u_int8_t*)LT_MENU_Keyboard34 /*"Prev Sec"*/, KDselect_prev_secondary ),

		KDEF( 2, 200, 296,(u_int8_t*)LT_MENU_Keyboard35 /*"Send Msg"*/, KDsend_msg),
		KDEF( 2, 200, 312,(u_int8_t*)LT_MENU_Keyboard1a /*"headlights"*/, KDheadlights),
		KDEF( 2, 200, 328,(u_int8_t*)LT_MENU_Keyboard1b /*"full rear view"*/, KDfull_rearview),
		// 4th page

		KDEF( 3, 200, 112, (u_int8_t*)LT_MENU_Keyboard37 /*"Mug Missile"*/, KDselect_secondary[ MUGMISSILE ] ),
		KDEF( 3, 200, 128, (u_int8_t*)LT_MENU_Keyboard38 /*"Solaris"*/, KDselect_secondary[ SOLARISMISSILE ] ),
		KDEF( 3, 200, 144, (u_int8_t*)LT_MENU_Keyboard39 /*"Scatter"*/, KDselect_secondary[ SCATTERMISSILE ] ),
		KDEF( 3, 200, 160, (u_int8_t*)LT_MENU_Keyboard40 /*"Gravgon"*/, KDselect_secondary[ GRAVGONMISSILE ] ),
		KDEF( 3, 200, 176, (u_int8_t*)LT_MENU_Keyboard41 /*"MFRL"*/, KDselect_secondary[ MULTIPLEMISSILE ] ),
		KDEF( 3, 200, 192, (u_int8_t*)LT_MENU_Keyboard42 /*"Titan Star"*/, KDselect_secondary[ TITANSTARMISSILE ] ),
		KDEF( 3, 200, 208, (u_int8_t*)LT_MENU_Keyboard46 /*"Thief Missile"*/, KDselect_secondary[ THIEFMISSILE ] ),

		KDEF( 3, 200, 232, (u_int8_t*)LT_MENU_Keyboard43 /*"Purge Mine"*/, KDselect_secondary[ PURGEMINE ] ),
		KDEF( 3, 200, 248, (u_int8_t*)LT_MENU_Keyboard44 /*"Pine Mine"*/, KDselect_secondary[ PINEMINE ] ),
		KDEF( 3, 200, 264, (u_int8_t*)LT_MENU_Keyboard45 /*"Quantum Mine"*/, KDselect_secondary[ QUANTUMMINE ] ),
		KDEF( 3, 200, 280, (u_int8_t*)LT_MENU_Keyboard47 /*"Spider Mine"*/, KDselect_secondary[ SPIDERMINE ] ),

		KDEF( 3, 200, 310, (u_int8_t*)LT_MENU_Keyboard48 /*"Show Messages"*/, KDshow_messages ),
		KDEF( 3, 200, 326, (u_int8_t*)LT_MENU_Keyboard49 /*"Show Statistics"*/, KDshow_stats ),
		KDEF( 3, 200, 342, (u_int8_t*)LT_MENU_Keyboard50 /*"Show Network Info"*/, KDshow_networkinfo ),

		{ 200, 32, 0, 0, 0, (u_int8_t*)"help3", 0, 0, nullptr, nullptr, nullptr, DrawKeyDefHelp3, nullptr, 0 },
		{ 200, 336, 0, 0, 0, (u_int8_t*)"help1", 0, 0, nullptr, nullptr, nullptr, DrawKeyDefHelp1, nullptr, 0 },
		{ 200, 352, 0, 0, 0, (u_int8_t*)"help2", 0, 0, nullptr, nullptr, nullptr, DrawKeyDefHelp2, nullptr, 0 },
		{ 200, 368, 0, 0, 0, (u_int8_t*)"Page", 0, 0, nullptr, nullptr, nullptr, DrawKeyDefPage, nullptr, 0 },
//		{ 200, 368, 0, 0, 0,  "Weapon selection keys", 0, 0, NULL, &MENU_WeaponKeys, MenuChange, MenuItemDrawName, NULL, 0 },

		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};

MENU	MENU_Controls = {
	(u_int8_t*)LT_MENU_Controls0 /*"Bike Controls"*/, InitControls, ExitControls, nullptr, 0,
	{
		{ 200, 112, 0, 0, 0, (u_int8_t*)LT_MENU_Controls1 /*"Configure controls"*/, 0, 0,	nullptr,					&MENU_Keyboard,				MenuChange,			MenuItemDrawName, nullptr, 0 },
		{ 200, 160, 0, 0, 0, (u_int8_t*)LT_MENU_Controls3 /*"Joystick          "*/, 0, 0,	&JoystickInput,			nullptr,						SelectToggle,		DrawToggle, nullptr, 0 },
		{ 200, 192, 0, 0, 0, (u_int8_t*)LT_MENU_Controls4 /*"Autoleveling      "*/,  0, 0,			&Autoleveling,			(void*)SetAutolevel,				SelectToggle,		DrawToggle, nullptr, 0 },
		{ 200, 224, 0, 0, 0, (u_int8_t*)LT_MENU_Controls5 /*"Invert X          "*/,  0, 0,			&Config.invert_turn,			nullptr,				SelectToggle,		DrawToggle, nullptr, 0 },
		{ 200, 240, 0, 0, 0, (u_int8_t*)LT_MENU_Controls6 /*"Invert Y          "*/,  0, 0,			&Config.invert_pitch,			nullptr,				SelectToggle,		DrawToggle, nullptr, 0 },
		{ 200, 272, 0, 0, 0, (u_int8_t*)LT_MENU_Controls7 /*"X Sensitivity     "*/, 0, 0,		&SensitivityXSlider,		nullptr,						SelectSlider,		DrawSlider, nullptr, 0 },
		{ 200, 288, 0, 0, 0, (u_int8_t*)LT_MENU_Controls8 /*"Y Sensitivity     "*/, 0, 0,		&SensitivityYSlider,		nullptr,						SelectSlider,		DrawSlider, nullptr, 0 },
		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};

// in-game-menu
MENU	MENU_Detail = {
	(u_int8_t*)LT_MENU_Detail0 /*"Detail Levels"*/, nullptr, ExitDetailLevels, nullptr, 0,
	{
		{ 200, 180, 0, 0, 0, (u_int8_t*)LT_MENU_Detail4/*"Team Info"*/,     0, 0,  &HudOpts.ShowTeamInfo,     nullptr,SelectToggle,DrawToggle,nullptr, 0 },
		{ 200, 196, 0, 0, 0, (u_int8_t*)"MATURE CONTENT      ", 0, 0, &MatureContent, nullptr, SelectMatureContentToggle, DrawMatureContentToggle,	nullptr, 0 },
		{ 200, 212, 0, 0, 0, (u_int8_t*)LT_MENU_Detail12/*"Water Detail"*/, 0, 0,	&WaterDetailSlider,nullptr,SelectSlider,DrawSlider,nullptr, 0 },
		{ 200, 228, 0, 0, 0, (u_int8_t*)LT_MENU_Detail13/*"gamma"*/,        0, 0,	&GammaSlider,      nullptr,SelectSlider,DrawSlider,nullptr, 0 },
		{-1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};

MENU	MENU_DebugMode = {
	(u_int8_t*)"Select Debug Mode" , InitDebugMode , nullptr , nullptr, 0,
	{

		{ 200, 96, 0, 0, 0, (u_int8_t*)"Show Plane RGB", 0, 0, &DebugViews.ShowPlaneRGB, nullptr, SelectToggle, DrawToggle, nullptr, 0 },

		{ 200, 144, 0, 0, 0, (u_int8_t*)"external forces", 0, 0, &DebugViews.ShowEFZones, nullptr, SelectToggle, DrawToggle, nullptr, 0 },
		{ 200, 160, 0, 0, 0, (u_int8_t*)"show teleports", 0, 0, &DebugViews.ShowTeleports, nullptr, SelectToggle, DrawToggle, nullptr, 0 },
		{ 200, 176, 0, 0, 0, (u_int8_t*)"trigger zones", 0, 0, &DebugViews.ShowTrigZones, nullptr, SelectToggle, DrawToggle, nullptr, 0 },
		{ 200, 192, 0, 0, 0, (u_int8_t*)"bounding boxes", 0, 0, &DebugViews.ShowBoundingBoxes, nullptr, SelectToggle, DrawToggle, nullptr, 0 },
		{ 200, 208, 0, 0, 0, (u_int8_t*)"collision zones", 0, 0, &DebugViews.ShowColZones, nullptr, SelectToggle, DrawToggle, nullptr, 0 },
		{ 200, 224, 0, 0, 0, (u_int8_t*)"Untriggered Enemies", 0, 0, &DebugViews.ShowUntriggeredNMEs, nullptr, SelectToggle, DrawToggle, nullptr, 0 },

		{ 200, 256, 0, 0, 0, (u_int8_t*)"Screen Capture Mode ...on F8 key", 0, 0,		&ScreenSaving,		nullptr,	SelectToggle,	DrawToggle, nullptr, 0 },
		{ 200, 272, 0, 0, 0, (u_int8_t*)"Old BSP Cube", 0, 0, &DebugViews.OldNodeCube, nullptr, SelectToggle, DrawToggle, nullptr, 0 },
		{ 200, 288, 0, 0, 0, (u_int8_t*)"BSP Node Cube", 0, 0, &DebugViews.NodeCube, nullptr, SelectToggle, DrawToggle, nullptr, 0 },
		{ 200, 304, 0, 0, 0, (u_int8_t*)"BSP Nodes tested", 0, 0, &DebugViews.NodeCubeType, nullptr, SelectToggle, DrawToggle, nullptr, 0 },

		{ 200, 336, 0, 0, 0, (u_int8_t*)"Show Nodes", 0, 0, &DebugViews.ShowNode, (void*)ShowNodeToggle, SelectToggle, DrawToggle, nullptr, 0 },
		{ 200, 352, 0, 0, 0, (u_int8_t*)"Show Startpoints", 0, 0, &DebugViews.ShowStartPoints, (void*)ShowStartPointsToggle, SelectToggle, DrawToggle, nullptr, 0 },

		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};

MENU	MENU_SelectBike = {
	(u_int8_t*)LT_MENU_SelectBike0 /*"Select Bike"*/ , InitBikeList , nullptr , nullptr,	0,
	{
		{ 200, 128, 0, 0, 0, (u_int8_t*)LT_MENU_SelectBike1 /*"Choose From..."*/, 0, 0, &BikeList, (void*)ExitBikeSelection , SelectList , DrawList, nullptr, 0 } ,
		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};

MENU	MENU_SelectBikeComputer = {
	(u_int8_t*)LT_MENU_SelectBikeComputer0 /*"Select Bike Computer"*/ , InitBikeComputerMenu , nullptr , nullptr,	0,
	{
		{ 200, 128, 0, 0, 0, (u_int8_t*)LT_MENU_SelectBikeComputer1 /*"Choose From..."*/, 0, 0, &BikeComputerList, (void*)ExitBikeComputerSelection , SelectList , DrawList, nullptr, 0 } ,
		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};

MENU	MENU_NEW_ChangeBikeComputer = {
	(u_int8_t*)LT_MENU_NEW_ChangeBikeComputer0 /*"Select Bike Computer"*/ , InitBikeComputerMenu , nullptr , nullptr,	0,
	{
		{ 0, 0, 200, 20, 0, (u_int8_t*)LT_MENU_NEW_ChangeBikeComputer1 /*"Choose bike computer..."*/, FONT_Medium, TEXTFLAG_CentreX | TEXTFLAG_CentreY, nullptr, nullptr , nullptr , DrawFlatMenuItem, nullptr, 0 } ,
		{ 15 , 30, 100, 150, 0, (u_int8_t*)LT_MENU_NEW_ChangeBikeComputer2 /*"list..."*/ , FONT_Small, TEXTFLAG_SuppressHighlight | TEXTFLAG_AutoSelect | TEXTFLAG_ForceFit | TEXTFLAG_CentreY , &BikeComputerList, (void*)ExitBikeComputerSelection , SelectList , DrawFlatMenuList, nullptr, 0},

		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, (u_int8_t*)nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};

MENU	MENU_SelectScreenMode = {
	(u_int8_t*)LT_MENU_SelectScreenMode0 /*"Select Screen Mode"*/ , MakeModeList , MenuSelectMode , nullptr, 0,
	{
		{ 200, 128, 0, 0, 0, (u_int8_t*)LT_MENU_SelectScreenMode1 /*"Choose From..."*/, 0, 0, &ModeList, nullptr , SelectList , DrawList, nullptr, 0 } ,
		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};

/*XXX*/
MENU	MENU_Visuals = {
	(u_int8_t*)LT_MENU_Visuals0 /*"Visuals"*/, nullptr, nullptr, nullptr, 0,
	{
		{ 200, 128 + ( 0*16 ), 0, 0, 0, (u_int8_t*)LT_MENU_Visuals1		/*"Select Screen Mode"		*/, 0, 0, nullptr,									&MENU_SelectScreenMode,		MenuChange,			MenuItemDrawName,		nullptr, 0 },

		{ 200, 128 + ( 2*16 ), 0, 0, 0, (u_int8_t*)"TEXT SCALE", 0, 0,	&TextScaleSlider,	nullptr,	SelectSlider,	DrawSlider, nullptr, 0 },

		{ 200, 128 + ( 3*16 ), 0, 0, 0, (u_int8_t*)"HUD COLOUR ", 0, 0, &MsgColours.HUDColour,	nullptr,		SelectColourToggle,	DrawMessagesToggle,	nullptr, 0 },
		{ 200, 128 + ( 4*16 ), 0, 0, 0, (u_int8_t*)"MENU COLOUR ", 0, 0, &InGameMenuColour,	nullptr,		SelectColourToggle,	DrawMessagesToggle,	nullptr, 0 },
		{ 200, 128 + ( 5*16 ), 0, 0, 0, (u_int8_t*)LT_MENU_InGame28	/*"normal kill messages"		*/, 0, 0, &MsgColours.KillMessageColour,				nullptr,										SelectColourToggle,	DrawMessagesToggle,	nullptr, 0 },
		{ 200, 128 + ( 6*16 ), 0, 0, 0, (u_int8_t*)LT_MENU_InGame29	/*"milestone kill messages"	*/, 0, 0,	&MsgColours.MilestoneMessagesColour,	nullptr,										SelectColourToggle,	DrawMessagesToggle,	nullptr, 0 },
		{ 200, 128 + ( 7*16 ), 0, 0, 0, (u_int8_t*)LT_MENU_InGame30	/*"system messages"		*/, 0, 0,	&MsgColours.SystemMessageColour,		nullptr,										SelectColourToggle,	DrawMessagesToggle,	nullptr, 0 },
		{ 200, 128 + ( 8*16 ), 0, 0, 0, (u_int8_t*)LT_MENU_InGame31	/*"flag/bounty messages"	*/, 0, 0,	&MsgColours.FlagMessageColour,				nullptr,										SelectColourToggle, DrawMessagesToggle,	nullptr, 0 },
		{ 200, 128 + ( 9*16 ), 0, 0, 0, (u_int8_t*)LT_MENU_InGame32	/*"player messages"			*/, 0, 0,	&MsgColours.PlayerMessageColour,			nullptr,										SelectColourToggle,	DrawMessagesToggle,	nullptr, 0 },
		{ 200, 128 + ( 10*16 ), 0, 0, 0, (u_int8_t*)LT_MENU_InGame33	/*"pickup messages"			*/, 0, 0,	&MsgColours.PickupMessageColour,			nullptr,										SelectColourToggle,	DrawMessagesToggle,	nullptr, 0 },
		{ 200, 128 + ( 11*16 ), 0, 0, 0, (u_int8_t*)LT_MENU_InGame34	/*"taunt messages"			*/, 0, 0,	&MsgColours.TauntMessageColour,			nullptr,										SelectColourToggle,	DrawMessagesToggle,	nullptr, 0 },
		{ 200, 128 + ( 12*16 ), 0, 0, 0, (u_int8_t*)LT_MENU_InGame35	/*"your messages"			*/, 0, 0,	&MsgColours.MyMessageColour,				nullptr,										SelectColourToggle,	DrawMessagesToggle,	nullptr, 0 },
		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};

#ifdef __3DS__
MENU	MENU_3DS_Visuals = {
	(u_int8_t*)"3DS Visual Settings", nullptr, (MenuFunc) SetGamePrefs, nullptr, 0,
	{
		{ 200, 128 + ( 0*16 ), 0, 0, 0, (u_int8_t*)"Object shine",      0, 0, &VideoOpts.g_object_shine,      nullptr, SelectToggle, DrawToggle, nullptr, 0 },
		{ 200, 128 + ( 1*16 ), 0, 0, 0, (u_int8_t*)"Wall detail",       0, 0, &VideoOpts.g_wall_detail,       nullptr, SelectToggle, DrawToggle, nullptr, 0 },
		{ 200, 128 + ( 2*16 ), 0, 0, 0, (u_int8_t*)"Invert 3D depth",   0, 0, &VideoOpts.g_stereo_invert,     nullptr, SelectToggle, DrawToggle, nullptr, 0 },
		{ 200, 128 + ( 3*16 ), 0, 0, SLIDER_User, (u_int8_t*)"3D style", 0, 0, &StereoStyleSlider, nullptr, SelectSlider, Draw3DStyleSlider, nullptr, 0 },
		{ 200, 128 + ( 4*16 ), 0, 0, SLIDER_Value, (u_int8_t*)"3D depth", 0, 0, &StereoDepthSlider, nullptr, SelectSlider, DrawSlider, nullptr, 0 },
		{ 200, 128 + ( 5*16 ), 0, 0, 0, (u_int8_t*)"2x AA",           0, 0, &VideoOpts.g_antialias,     nullptr, SelectToggle, DrawToggle, nullptr, 0 },
		{ 200, 128 + ( 6*16 ), 0, 0, 0, (u_int8_t*)"800px Mode",      0, 0, &VideoOpts.g_wide_800,      nullptr, SelectToggle, DrawToggle, nullptr, 0 },
		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};

/* Remove the "800px Mode" row from one 3DS Visual Settings menu. The row is found
 * by the VideoOpts.g_wide_800 pointer it toggles — unique to it within these menus,
 * so the search does not depend on label text or a fixed index — and every later
 * item is shifted down one slot, the x == -1 terminator included, so the terminator
 * closes the list where the row was and no blank or selectable slot is left behind.
 *
 * Idempotent: once removed no item carries that pointer, so a repeat call finds
 * nothing and changes nothing. No allocation: the array is the menu's own fixed
 * MENUITEM[MAXMENUITEMS] and the row count only shrinks, so capacity is never a
 * concern (these menus hold a handful of rows). */
static void hide_wide800_row( MENU *menu )
{
	int i = 0;

	while ( menu->Item[i].x >= 0 && menu->Item[i].Variable != (void *)&VideoOpts.g_wide_800 )
		i++;

	if ( menu->Item[i].x < 0 )
		return;		/* already removed, or this menu never had the row */

	do {
		menu->Item[i] = menu->Item[i + 1];
		i++;
	} while ( menu->Item[i].x >= 0 );
}

/* Drop the "800px Mode" row from both 3DS Visual Settings menus on a console that
 * cannot do wide mode — the original Old 2DS. Called from GetGamePrefs, which runs
 * once at start-up after platform_init (so the CFGU model query behind
 * platform_wide_mode_supported is ready) and before any menu is drawn. On every
 * other model the menus are left exactly as declared. */
static void hide_unsupported_wide800_rows( void )
{
	if ( platform_wide_mode_supported() )
		return;

	hide_wide800_row( &MENU_NEW_3DS_Visuals );
	hide_wide800_row( &MENU_3DS_Visuals );

	/* The flat front-end menu lays its rows out at fixed y positions, with the 800px
	 * row at y=136 and "back" below it at y=164; removing the row leaves a gap, so
	 * pull "back" up into the vacated slot. It moves to 136 and not to 120 because
	 * 120 is the "2x AA" row, which every 3DS model has — an Old 2DS shows the AA
	 * row and hides only the wide one, so the two must not overlap.
	 *
	 * The old in-game menu's 800px row is the last one, so removing it shifts nothing
	 * and the "2x AA" row at 128+(5*16) simply becomes the last row there. */
	for ( MENUITEM *item = MENU_NEW_3DS_Visuals.Item; item->x >= 0; item++ )
		if ( item->FuncSelect == MenuItemBack ) {
			item->y    = 136;
			item->ymax = 136;
			break;
		}
}

#endif

MENU	MENU_Options = {
	(u_int8_t*)LT_MENU_Options0/*"Options"*/, nullptr, (MenuFunc) SetGamePrefs, nullptr, 0,
	{
#ifdef __3DS__
		{ 200, 128, 0, 0, 0, (u_int8_t*)"3DS Visual Settings",			0, 0, nullptr,						&MENU_3DS_Visuals,		MenuChange,		MenuItemDrawName,	nullptr, 0 },
#else
		{ 200, 128, 0, 0, 0, (u_int8_t*)LT_MENU_Options1	/*"Visuals"*/,				0, 0, nullptr,						&MENU_Visuals,			MenuChange,		MenuItemDrawName,	nullptr, 0 },
#endif
		{ 200, 144, 0, 0, 0, (u_int8_t*)LT_MENU_Options2	/*"Sound FX and Music"*/,	0, 0, nullptr,						&MENU_NEW_InGameSound,	MenuChange,		MenuItemDrawName,	nullptr, 0 },
		{ 200, 160, 0, 0, 0, (u_int8_t*)LT_MENU_Options3	/*"Detail Levels"*/,		0, 0, nullptr,						&MENU_Detail,			MenuChange,		MenuItemDrawName,	nullptr, 0 },
		{ 200, 176, 0, 0, 0, (u_int8_t*)LT_MENU_Options4	/*"Show Frame Rate "*/,		0, 0, &DebugViews.ShowFrameRate,	nullptr,					SelectToggle,	DrawToggle,			nullptr, 0 },
		{ 200, 192, 0, 0, 0, (u_int8_t*)LT_MENU_Options8	/*"Show Extra Info "*/,		0, 0, &DebugViews.ShowInfo,		nullptr,					SelectToggle,	DrawToggle,			nullptr, 0 },
		{ 200, 208, 0, 0, 0, (u_int8_t*)LT_MENU_Options9	/*"Show Weapon Kills"*/,	0, 0, &HudOpts.ShowWeaponKills,			nullptr,					SelectToggle,	DrawToggle,			nullptr, 0 },
		{ 200, 224, 0, 0, 0, (u_int8_t*)LT_MENU_Options13	/*"Show Players on HUD"*/,	0, 0, &HudOpts.ShowPlayersOnHUD,		nullptr,					SelectToggle,	DrawToggle,			nullptr, 0 },
		{ 200, 240, 0, 0, 0, (u_int8_t*)"HUD Show Kills Only",	0, 0, &HudOpts.ShowPlayersOnHUDbyKills,nullptr,SelectToggle,DrawToggle,nullptr, 0 },
		{ 200, 256, 0, 0, 0, (u_int8_t*)"HUD Show Inventory",	0, 0, &HudOpts.ShowWeaponsPossessedOnHUD,nullptr,SelectToggle,DrawToggle,nullptr, 0 },
		{ 200, 272, 0, 0, 0, (u_int8_t*)"HUD Show Clock",	0, 0, &HudOpts.ShowClockOnHUD,nullptr,SelectToggle,DrawToggle,nullptr, 0 },
		{ 200, 288, 0, 0, 0, (u_int8_t*)"HUD Show KPM",	0, 0, &HudOpts.ShowKPMOnHUD,nullptr,SelectToggle,DrawToggle,nullptr, 0 },
		{ 200, 304, 0, 0, 0, (u_int8_t*)"HUD Show Speed",	0, 0, &HudOpts.ShowSpeedOnHUD,nullptr,SelectToggle,DrawToggle,nullptr, 0 },
		{ 200, 320, 0, 0, 0, (u_int8_t*)"Show Health Above Bikes", 0, 0, &HudOpts.ShowPlayerHealthAboveBikes,nullptr,SelectToggle,DrawToggle,nullptr, 0 },
		{ 200, 336, 0, 0, 0, (u_int8_t*)"Show Health By Scores", 0, 0, &HudOpts.ShowPlayerHealthByScores,nullptr,SelectToggle,DrawToggle,nullptr, 0 },
		{ 200, 352, 0, 0, 0, (u_int8_t*)"Scale Font Above Bikes", 0, 0, &HudOpts.ScaleFontPlayerHealthAboveBikes,nullptr,SelectToggle,DrawToggle,nullptr, 0 },
		{	-1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};

MENU	MENU_SetUpBiker = {
	(u_int8_t*)LT_MENU_SetUpBiker0 /*"Set Up Biker"*/ , InitBikerMenu, ExitBikerMenu, nullptr, 0,
	{
		{ 200, 128, 0, 0, 0, (u_int8_t*)LT_MENU_SetUpBiker1 /*"Create New Biker  "*/, 0, 0, &PilotNameInGame, nullptr,  SelectText, DrawTextItem, nullptr, 0 } ,
		{ 200, 144, 0, 0, 0, (u_int8_t*)LT_MENU_SetUpBiker2 /*"Bike Controls"*/, 0, 0, nullptr, &MENU_Controls, MenuChange, MenuItemDrawName, nullptr, 0 },
		{ 200, 160, 0, 0, 0, (u_int8_t*)LT_MENU_SetUpBiker3 /*"Select Bike"*/, 0, 0, nullptr, &MENU_SelectBike, MenuChange, MenuItemDrawName, nullptr, 0 },
		{ 200, 176, 0, 0, 0, (u_int8_t*)LT_MENU_SetUpBiker4 /*"Select Bike Computer"*/, 0, 0, nullptr, &MENU_SelectBikeComputer, MenuChange, MenuItemDrawName, nullptr, 0 },
		{ 200, 192, 0, 0, 0, (u_int8_t*)LT_MENU_SetUpBiker5 /*"Choose From..."*/, 0, 0, &PilotList, (void*)SelectPilot , SelectList , DrawList, nullptr, 0 } ,
		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};


MENU	MENU_Save = { (u_int8_t*)LT_MENU_Save0 /*"Save Menu"*/ , nullptr , nullptr , nullptr, 0,
					{ {	200 , 176, 0, 0, 0, (u_int8_t*)LT_MENU_Save1 /*"Save Pickups"*/ , 0, 0, nullptr, nullptr , SavePickups , MenuItemDrawName, nullptr, 0 } ,
					  {	-1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 } } };

/* The title's first frame (TitleInitDone) copies MENU_NEW_Start, or a
 * quick-start menu, over this. Until then it must still be a valid menu:
 * InitView (the title load) calls MenuRestart( &MENU_Start ) before that
 * first frame, and MenuRestart scans the items for a select callback up to
 * the x = -1 terminator. The header and first item are the 1998 main
 * menu's, so that early restart does exactly what it always did. */
MENU	MENU_Start = { (u_int8_t*)"Forsaken" , InitStartMenu , nullptr , nullptr, 0,
					{ OLDMENUITEM( 200 , 112,  (u_int8_t*)"Set Up Biker  ", (void *)biker_name, &MENU_SetUpBiker, MenuChange, DrawNameVar ),
					  {	-1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 } } };

MENU	MENU_Host_Options = { (u_int8_t*)"HOST OPTIONS FOR THIS GAME" , InitHostMenu , nullptr , nullptr,	0,
			{
					OLDMENUITEM( 200, 112, (u_int8_t*)LT_MENU_InGame27		/*"collision perspective"		*/,	&ColPerspective,				nullptr,								SelectToggle,	DrawColToggle),
					OLDMENUITEM( 200, 128, (u_int8_t*)LT_MENU_InGame36		/*"short packets"				*/,	&UseShortPackets,			nullptr,								SelectToggle,	DrawToggle),
					OLDMENUITEM( 200, 160, (u_int8_t*)LT_MENU_Options5		/*"Packets Per Second"		*/,	(void*)&PacketsSlider,		nullptr,								SelectSlider,	DrawSlider),
					OLDMENUITEM( 200, 176, (u_int8_t*)LT_MENU_InGame6		/*"Level Select"				*/,	nullptr,								&MENU_LevelSelect,			MenuChange,	MenuItemDrawName),
					OLDMENUITEM( 200, 192, (u_int8_t*)LT_MENU_RemovePlayer	/*"remove player"				*/,	&HostPlayersList,				(void*)HostListPlayerSelected,		SelectList,		DrawList ),

			{	-1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 } }
};

MENU	MENU_Watch_Options = { (u_int8_t*)LT_MENU_InGame24 /*"Watch Options"*/ , InitWatchList , nullptr , nullptr,	0,
			{
				OLDMENUITEM( 200, 112, (u_int8_t*)LT_MENU_InGame24	/*"Watch Player"*/,	&HostPlayersList, (void*)WatchPlayerSelected, SelectList, DrawList ),
			{	-1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 } }
};

MENU	MENU_InGame = { (u_int8_t*)LT_MENU_InGame0 /*"Forsaken"*/ , InitInGameMenu , ExitInGameMenu , nullptr,	0,
			{
					  OLDMENUITEM( 200, 112, (u_int8_t*)LT_MENU_InGame1  /*"Set Up Biker"				*/,	(void *)biker_name,			&MENU_SetUpBiker,		MenuChange,				DrawNameVar),
					  OLDMENUITEM( 200, 128, (u_int8_t*)LT_MENU_InGame2  /*"Toggle Full Screen"		*/,	nullptr,						nullptr,					MenuGoFullScreen,		MenuItemDrawName),
					  OLDMENUITEM( 200, 144, (u_int8_t*)LT_MENU_InGame3  /*"Load Game"					*/,	nullptr,						&MENU_LoadSavedGame,	MenuChange,				MenuItemDrawName),
					  OLDMENUITEM( 200, 160, (u_int8_t*)LT_MENU_InGame4  /*"Save Game"					*/,	nullptr,						&MENU_SaveGame,			MenuChange,				MenuItemDrawName),
#ifdef __3DS__
					  OLDMENUITEM( 200, 176, (u_int8_t*)"3DS Visual Settings",						nullptr,						&MENU_3DS_Visuals,		MenuChange,				MenuItemDrawName),
#else
					  OLDMENUITEM( 200, 176, (u_int8_t*)LT_MENU_InGame5  /*"Options"					*/,	nullptr,						&MENU_Options,			MenuChange,				MenuItemDrawName),
#endif
#if defined(__3DS__)
					  OLDMENUITEM( 200, 208, (u_int8_t*)"3DS Controls",                                nullptr,                       nullptr,                    SelectControlsRemap,    MenuItemDrawName),
#endif
					  OLDMENUITEM( 200, 192, (u_int8_t*)LT_MENU_InGame26 /*"Host Options"				*/,	nullptr,						&MENU_Host_Options,		MenuChange,				MenuItemDrawName),
					  OLDMENUITEM( 200, 224, (u_int8_t*)LT_MENU_InGame8  /*"Quit to Main Menu"			*/,	nullptr,						nullptr,					SelectQuitCurrentGame,	MenuItemDrawName),
					  OLDMENUITEM( 200, 240, (u_int8_t*)LT_MENU_InGame25 /*"Quit to desktop"			*/,	nullptr,						nullptr,					SelectQuit,				MenuItemDrawName),

					  OLDMENUITEM( 200, 256, (u_int8_t*)LT_MENU_InGame24 /*"Watch Player"*/, nullptr, &MENU_Watch_Options, MenuChange, MenuItemDrawName),
#if defined(__3DS__)
					  OLDMENUITEM( 200, 272, (u_int8_t*)"Sound Volume",                                nullptr,                       &MENU_NEW_InGameSound,      MenuChange,             MenuItemDrawName),
#endif
#ifdef DEBUG_ON
					  OLDMENUITEM( 200, 272, (u_int8_t*)LT_MENU_InGame11 /*"Debugging"					*/,	&DebugViews.DebugInfo,					(void*)DebugModeChanged,		SelectToggle,			DrawToggle),
#endif
					  OLDMENUITEM( 200, 304, (u_int8_t*)LT_MENU_InGame14 /*"Save Menu"					*/,	nullptr,						&MENU_Save,				MenuChange,				MenuItemDrawName),
					  OLDMENUITEM( 200, 320, (u_int8_t*)LT_MENU_InGame15 /*"Debug Menu"				*/,	nullptr,						&MENU_DebugMode,		MenuChange,				MenuItemDrawName),


					  {	-1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 } }
};


MENU	MENU_InGameSingle = { (u_int8_t*)LT_MENU_InGame0 /*"Forsaken"*/ , InitInGameMenu , ExitInGameMenu , nullptr,	0,
			{
					  OLDMENUITEM( 200, 112, (u_int8_t*)LT_MENU_InGame1  /*"Set Up Biker"				*/,	(void *)biker_name,			&MENU_SetUpBiker,		MenuChange,				DrawNameVar),
#ifndef __3DS__
					  OLDMENUITEM( 200, 128, (u_int8_t*)LT_MENU_InGame2  /*"Toggle Full Screen"		*/,	nullptr,						nullptr,					MenuGoFullScreen,		MenuItemDrawName),
#endif
					  OLDMENUITEM( 200, 144, (u_int8_t*)LT_MENU_InGame3  /*"Load Game"					*/,	nullptr,						&MENU_LoadSavedGame,	MenuChange,				MenuItemDrawName),
					  OLDMENUITEM( 200, 160, (u_int8_t*)LT_MENU_InGame4  /*"Save Game"					*/,	nullptr,						&MENU_SaveGame,			MenuChange,				MenuItemDrawName),
#ifdef __3DS__
					  OLDMENUITEM( 200, 176, (u_int8_t*)"3DS Visual Settings",						nullptr,						&MENU_3DS_Visuals,		MenuChange,				MenuItemDrawName),
#else
					  OLDMENUITEM( 200, 176, (u_int8_t*)LT_MENU_InGame5  /*"Options"					*/,	nullptr,						&MENU_Options,			MenuChange,				MenuItemDrawName),
#endif
#if defined(__3DS__)
					  OLDMENUITEM( 200, 192, (u_int8_t*)"Sound Volume",                                nullptr,                       &MENU_NEW_InGameSound,      MenuChange,             MenuItemDrawName),
#endif
#if defined(__3DS__)
					  OLDMENUITEM( 200, 208, (u_int8_t*)"3DS Controls",                                nullptr,                       nullptr,                    SelectControlsRemap,    MenuItemDrawName),
#endif
					  OLDMENUITEM( 200, 224, (u_int8_t*)LT_MENU_InGame8  /*"Quit to Main Menu"			*/,	nullptr,						nullptr,					SelectQuitCurrentGame,	MenuItemDrawName),
#ifndef __3DS__
					  OLDMENUITEM( 200, 240, (u_int8_t*)LT_MENU_InGame25 /*"Quit to desktop"			*/,	nullptr,						nullptr,					SelectQuit,				MenuItemDrawName),
#endif
#ifdef DEBUG_ON
					  OLDMENUITEM( 200, 272, (u_int8_t*)LT_MENU_InGame11 /*"Debugging"					*/,	&DebugViews.DebugInfo,					(void*)DebugModeChanged,		SelectToggle,			DrawToggle),
#endif
					  OLDMENUITEM( 200, 304, (u_int8_t*)LT_MENU_InGame14 /*"Save Menu"					*/,	nullptr,						&MENU_Save,				MenuChange,				MenuItemDrawName),
					  OLDMENUITEM( 200, 320, (u_int8_t*)LT_MENU_InGame15 /*"Debug Menu"				*/,	nullptr,						&MENU_DebugMode,		MenuChange,				MenuItemDrawName),

					  {	-1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 } }
};

MENU	MENU_ForceAbort = {
	(u_int8_t*)"Sorry Directplay has forced you to quit due to 1 of its bugs" , nullptr , nullptr , nullptr, 0,
	{
		 OLDMENUITEM(200, 112, (u_int8_t*)"Restart",	nullptr,	&MENU_Start,	MenuChange,		MenuItemDrawName),
		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};

MENU	MENU_GotoRoom = {
	(u_int8_t*)"Go to Specific Room" , InitDebugMenu, nullptr, nullptr, 0,
	{
		{ 200, 128, 0, 0, 0, (u_int8_t*)"Enter Room Name  ", 0, 0, &RoomName, nullptr,  SelectText, DrawTextItem, nullptr, 0 } ,
		{ 200, 144, 0, 0, 0, (u_int8_t*)"Choose Room From...", 0, 0, &RoomList, (void*)ChooseRoom , SelectList , DrawList, nullptr, 0 } ,

		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};

MENU	MENU_DebugHelp =
{
	(u_int8_t*)"Debug Help", nullptr, nullptr, nullptr, 0,
	{
		HELPKEY( 200, 112, (u_int8_t*)"S+F1",	(u_int8_t*)"Toggle debug help screen" ),
		HELPKEY( 200, 128, (u_int8_t*)"S+F2",	(u_int8_t*)"Increase FOV" ),
		HELPKEY( 200, 144, (u_int8_t*)"S+F3",	(u_int8_t*)"Decrease FOV" ),
		HELPKEY( 200, 160, (u_int8_t*)"C+S+F2",(u_int8_t*)"Reset FOV" ),
		HELPKEY( 200, 176, (u_int8_t*)"S+F4",	(u_int8_t*)"Go to specific room" ),
		HELPKEY( 200, 192, (u_int8_t*)"S+F5",	(u_int8_t*)"Go to next start position" ),
		HELPKEY( 200, 208, (u_int8_t*)"S+F6",	(u_int8_t*)"toggle object clipping" ),
		HELPKEY( 200, 224, (u_int8_t*)"S+F7",	(u_int8_t*)"show bounding boxes" ),
		HELPKEY( 200, 240, (u_int8_t*)"S+F8",	(u_int8_t*)"show external forces" ),
		HELPKEY( 200, 256, (u_int8_t*)"S+F9",	(u_int8_t*)"Cycle portal display" ),
		HELPKEY( 200, 272, (u_int8_t*)"S+F10",	(u_int8_t*)"show trigger zones" ),
		HELPKEY( 200, 288, (u_int8_t*)"S+F11",	(u_int8_t*)"Cycle collision skin" ),
		HELPKEY( 200, 304, (u_int8_t*)"S+F12",	(u_int8_t*)"Toggle collision detection" ),

		HELPKEY( 200, 320, (u_int8_t*)"C+F1",	(u_int8_t*)"show teleports" ),
		HELPKEY( 200, 336, (u_int8_t*)"S+F2",	(u_int8_t*)"show trigger zones" ),

		{ 200, 352, 0, 0, 0, (u_int8_t*)"Return to game", 0, 0, nullptr, nullptr, MenuItemBack, MenuItemDrawName, nullptr, 0 },

		{ -1 , -1, 0, 0, 0, (u_int8_t*)"" , 0, 0, nullptr, nullptr , nullptr , nullptr, nullptr, 0 }
	}
};


const char *BikerText[MAXBIKETYPES] =
{

	//BORG
	LT_BorgBikerText,

	//BEARD
	LT_BeardBikerText,

	//LAJAY
	LT_LAJayBikerText,

	//EXCOP
	LT_ExCopBikerText,

	//TRUCKER
	LT_TruckerBikerText,

	//FOETOED
	LT_FoetoedBikerText,

	//JAPG
	LT_JapBirdBikerText,

	//NUTTA
	LT_NuttaBikerText,

	//SEPTRE
	LT_SceptreBikerText,

	//JO
	LT_JoBikerText,

	//SHARK - CUVEL CLARK
	LT_SharkBikerText,

	//HK-5
	LT_HK5BikerText,

	//NUBIA
	LT_NubiaBikerText,

	//MEPHISTOFUN
	LT_MophistoBikerText,

	//CERBERO
	LT_CerberoBikerText,

	//SLEEK - EARL SLEEK
	LT_SleekBikerText,

	//FLYGIRL
	LT_FlygirlBikerText,
};


/*===================================================================
		Globals ...
===================================================================*/

constexpr int MAXHIGHLIGHTITEMS = 8;

MENU * CurrentMenu = nullptr;
MENUITEM * CurrentMenuItem = nullptr;

/* Called from input_3ds.cpp to check if a menu is open without
 * pulling in the full title.h dependency chain. */
int _3ds_is_menu_open(void) { return CurrentMenu != nullptr; }
TEXTINFO * HighlightItem[MAXHIGHLIGHTITEMS];
HighlightType HighlightStatus[MAXHIGHLIGHTITEMS];
int CurrentHighlightItem;

MENU *MenuStack[ MAXMENULEVELS ];
MENUITEM *MenuItemStack[ MAXMENULEVELS ];
TEXTINFO *TextStack[ MAXTEXTITEMS ];
int MenuStackLevel = 0;
int TextStackLevel = 0;

bool TitleOnceOnly = true;

VECTOR View, Look, Up, DiscLookPos, DiscViewPos, StartLookPos, StartViewPos;

/* The title screen has six discs. A menu item's y is the disc index only for
 * the disc menus; the flat VDU menus (the update menu, the error message) use
 * y as a screen coordinate, so their y must never index the disc arrays. */
constexpr int TITLE_DISCS = 6;

VECTOR OrigPos[NUMOFTITLEMODELS];

float rot[TITLE_DISCS], rotspeed[TITLE_DISCS], RotPause[TITLE_DISCS], StackY[7];

int DiscStatus, StackStatus, StackMode, RotWiggle[TITLE_DISCS], CurrentTextures[TITLE_DISCS], CurrentDiscHighlight, CurrentVDUHighlight, CameraStatus;
RotateDisc DifficultyDir;

constexpr int Judders = 7;

float JudderAngle[Judders] = {180.0F, 182.0F, 178.0F, 181.0F, 179.0F, 180.0F, 180.0F};

bool Turned[TITLE_DISCS], LastTurned[TITLE_DISCS], RotateSetup, DoHighlight, PanDone;

/* (extern declaration of ModelHeaders is at the top of this file —
 * the duplicate static definition that used to live here merged
 * with the real one in models.cpp only because of -fcommon, which
 * doesn't survive the array→pointer migration.) */

POLYANIM *PolyAnim[TITLE_DISCS];
MXLOADHEADER * Mxloadheader[6];

u_int16_t BikerScrPoly;
u_int16_t LevelScrPoly;

struct VDUINFO {
	VECTOR	Pos;
	VECTOR	Look;
	VECTOR	View;
	float	StartRot;
	float	EndRot;
	VECTOR BracketPos;
	float BracketStartRot;
	float BracketEndRot;
};


VECTOR CurrentVDUPos;
float VDUrot;

VDUINFO	LeftVDU, RightVDU;


bool InitialTexturesSet;
bool LevelDisplayed;
bool BikerDisplayed;

int BikeChars[MAXBIKETYPES] = {0,7,11,10,6,15,14,12,4,8,2,9,13,5,1, 3, -1};
u_int16_t BikeModelLookup[MAXBIKETYPES] = {TITLE_MODEL_Lokasenna, TITLE_MODEL_Beard, TITLE_MODEL_LAJay, TITLE_MODEL_ExCop, TITLE_MODEL_RexHardy,
								TITLE_MODEL_Foetoid, TITLE_MODEL_NimSoo, TITLE_MODEL_Nutta, TITLE_MODEL_Sceptre, TITLE_MODEL_Jo,
								TITLE_MODEL_Shark, TITLE_MODEL_HK5, TITLE_MODEL_Nubia, TITLE_MODEL_Mofisto, TITLE_MODEL_Cerbero, TITLE_MODEL_Slick, TITLE_MODEL_ExtraModels};
float BikeModelScale[MAXBIKETYPES] = {0.73F, 0.8F, 0.85F, 0.74F, 0.6F, 0.61F, 0.71F, 0.65F, 0.7F, 0.64F, 0.57F, 0.66F, 0.84F, 0.66F, 0.66F, 0.66F, 1.0F};

float HoloModelScale;

u_int16_t InterLevelModelLookup[MAXBIKETYPES] = { TITLE_MODEL_Crystal, TITLE_MODEL_GoldBar };
float InterLevelModelScale[MAXBIKETYPES] = {0.41F, 0.6F };

float *HoloScaleLookupTable;
u_int16_t *HoloModelLookup;


float	DiscExpand;
float	DiscSpeed;
float	DiscWiggleDistance;
bool	DiscExpandOut;
float	DiscPauseTime;
bool	DiscWiggleUp;
float HoloRotx = 0.0F;
float HoloRoty = 0.0F;
float HoloRotz = 0.0F;


VECTOR Holopad = {-486.0F, -86.0F, 497.0F};
float HolopadRange = 150.0F;

EXCLUDEDVERTICES MenuTVExcluded = {0, 0, 4, {30, 31, 32, 33}};
EXCLUDEDVERTICES MenuTVDummyExcluded = {0, 0, 4, {36, 37, 38, 39}};
EXCLUDEDVERTICES RoomExcluded = {0, 0, 8, {457, 458, 459, 460, 461, 462, 463, 464}};
EXCLUDEDVERTICES VduScreenExcluded = {0, 1, EXCLUDE_ALL, {0}};

int HoloTintVerts[24] = {10, 13, 17, 21, 25, 29, 33, 37, 41, 45, 49, 53, 11, 15, 19, 23, 27, 31, 35, 39, 43, 47, 51, 55};


/***************
new text globals
***************/
constexpr int VDU_Width = 200;

bool DrawTextItemBox;
float VDUoffsetX = 105.0F;
float VDUoffsetY = 15.0F;
u_int16_t screenpoly[MAXNUMOFSCRPOLYS];
int CurrentScreenPoly;
float	TEXTINFO_currentx;
float	TEXTINFO_currenty;
float	TEXTINFO_currentheight;
float	TEXTINFO_TextSpace;
float	TEXTINFO_LineSpace;
int		TEXTINFO_currentendpoint;
u_int16_t TextLookup[NUMSCREENFONTS][256];
MENUITEM *LastMenuItem;
bool ForceNewLine;

/***************
holo-bike stuff
***************/
int SelectedBikeFrame;
u_int16_t BikeLine[MAXNUMOF2DPOLYS];
u_int16_t CurrentHoloModel = INDEX_NONE;
bool LinesActive;
int CurrentLine;
VECTOR BikePos;
SCANLINES scanline[MAXNUMOF2DPOLYS];
float CurrentOffset;


/**************
new event globals
***************/
VECTOR OldLookPos;
VECTOR OldViewPos;
float OldVDUrot;
float RoomDarkness, OldRoomDarkness;

bool VDU_Ready;

/* The brightness the fading VDU text is drawn at (0 = dark, 1 = full). Only
 * text with TEXTFLAG_FadeBrightness uses it: the update menu's text fades up
 * after the green panel has slid into place. */
float Title_TextFade = 1.0F;

float HoloLightBrightness, OldHoloLightBrightness;

float OldHoloPadHeight;

VECTOR stackpos[8];

float MaxStackTheta = 170.0F;

int		StackJudderNum;
float	StackRotAmount;
float	OldStackRotAmount;


float SelectedBikeScale;
int	OldSelectedBike;
bool HolopadJudderReq;

float BracketRot, OldBracketRot;

float TeleTypeTimer;
int TeleTypeSkip;
bool NewTextCharDisplayed = false;


int OldMenuStatus;

// customisable display messages


const char *ToggleStatusOn = LT_ToggleStatusOn;
const char *ToggleStatusOff = LT_ToggleStatusOff;
const char *RadioBtnSelected = "*";
const char *RadioBtnNotSelected = "";
const char *EmptyString = "";
const char *UndefinedKey = LT_Undef;
const char *WaitingForConfirm = LT_SelectWhenReady;
const char *WaitingForReset = LT_WaitingForReset;
constexpr int MAXSLIDERINFOLENGTH = 32;
/**********************
new slider globals
***********************/
constexpr int MAXSLIDERSPERMENU = 8;
constexpr auto SLIDERSPEED = 1.0F;

struct ACTIVESLIDERINFO {
	MENUITEM *Item;
	bool	needs_refresh;
};

ACTIVESLIDERINFO ActiveSliderItem[MAXSLIDERSPERMENU];
/**********************
highlight box globals
***********************/


bool WasteAFrame = false;

/********************
weapon priority
*********************/
int WeaponList[ MAX( MAX_PRIMARY_WEAPONS, MAX_SECONDARY_WEAPONS ) ];
int16_t SelectedWeapon;
u_int16_t Num_Unused_Weapons;
MENUITEM *WeaponItem;
constexpr auto WEAPON_ChoosingFirst = false;
constexpr auto WEAPON_ChoosingSecond = true;
bool WeaponOrderStatus;
u_int16_t MaxWeapons;
int16_t *PriorityList;
int16_t *OrderList;
const char **DescriptionList;
bool *WeaponValid;

/*******************
text editing
********************/
float CursorTimer = 0.0F;
constexpr auto CursorInterval = 1.0F;


bool TitleInitDone;

/*********************
Multi-player messaging
*********************/
constexpr int MAX_TITLE_MSGS = 16;
constexpr int MAX_TITLE_MSG_SIZE = 128;
constexpr auto MAX_TITLE_MSG_TIME = 100.0F;
struct TITLEMSG {
	char text[MAX_TITLE_MSG_SIZE];
	float timer;
};
TITLEMSG TitleMsgQue[MAX_TITLE_MSGS];
int		TitleMsgQueStart, TitleMsgQueEnd, TotalTitleMsgs;
float TitleMessageTimer;


/**************
event stuff
***************/
TITLE_EVENT Title_Events[MAXTITLEEVENTS] = {

	{InitEventDiscPanFromRightInit, EventDiscPanInit, ExitEventDiscPanInit,	TITLE_TIMER_PanToDiscsInit, 0.0F, 0.8F, TITLE_EVENT_STATUS_IDLE},
	{InitEventLowerStack, EventLowerStack, ExitEventLowerStack,			TITLE_TIMER_PanToDiscsInit, 0.2F, 0.8F, TITLE_EVENT_STATUS_IDLE},
	{InitEventJudderStack, EventJudderStack, nullptr,			TITLE_TIMER_PanToDiscsInit, 0.8F, 1.0F, TITLE_EVENT_STATUS_IDLE},
	{InitEventLightenRoom, EventLightenRoom, nullptr,			TITLE_TIMER_PanToDiscsInit, 0.0F, 0.8F, TITLE_EVENT_STATUS_IDLE},

	{InitEventDiscPan, EventDiscPan, ExitEventDiscPanFromRight,				TITLE_TIMER_PanToDiscsFromRight, 0.3F, 1.0F, TITLE_EVENT_STATUS_IDLE},
	{InitEventRotateInRightVDU, EventRotateInRightVDU, nullptr,				TITLE_TIMER_PanToDiscsFromRight, 0.2F, 1.0F, TITLE_EVENT_STATUS_IDLE},
	{InitEventLightenRoom, EventLightenRoom, nullptr,							TITLE_TIMER_PanToDiscsFromRight, 0.3F, 1.0F, TITLE_EVENT_STATUS_IDLE},
	{InitEventFadeOffHoloLight, EventFadeOffHoloLight, ExitEventFadeOffHoloLight,				TITLE_TIMER_PanToDiscsFromRight, 0.0F, 0.2F, TITLE_EVENT_STATUS_IDLE},
	{InitEventShrinkBike, nullptr, nullptr,				TITLE_TIMER_PanToDiscsFromRight, 0.0F, 0.2F, TITLE_EVENT_STATUS_IDLE},
	{InitEventLowerHoloPad, EventLowerHoloPad, nullptr,						TITLE_TIMER_PanToDiscsFromRight, 0.2F, 0.5F, TITLE_EVENT_STATUS_IDLE},

	{InitEventDiscPan, EventDiscPan, nullptr,	TITLE_TIMER_PanToDiscsFromLeft, 0.0F, 1.0F, TITLE_EVENT_STATUS_IDLE},
	{InitEventRotateInLeftVDU, EventRotateInLeftVDU, nullptr,		TITLE_TIMER_PanToDiscsFromLeft, 0.0F, 1.0F, TITLE_EVENT_STATUS_IDLE},
	{InitEventLightenRoom, EventLightenRoom, nullptr,				TITLE_TIMER_PanToDiscsFromLeft, 0.0F, 1.0F, TITLE_EVENT_STATUS_IDLE},

	{InitEventRightVDUPan, EventRightVDUPan, ExitEventVDUPan,	TITLE_TIMER_PanToRightVDU, 0.0F, 0.6F, TITLE_EVENT_STATUS_IDLE},
	{InitEventRotateOutRightVDU, EventRotateOutRightVDU, ExitEventRotateOutVDU,	TITLE_TIMER_PanToRightVDU, 0.3F, 0.6F, TITLE_EVENT_STATUS_IDLE},
	{InitEventDarkenRoom, EventDarkenRoom, nullptr,				TITLE_TIMER_PanToRightVDU, 0.0F, 0.6F, TITLE_EVENT_STATUS_IDLE},
	{InitEventFadeOnHoloLight, EventFadeOnHoloLight, nullptr,		TITLE_TIMER_PanToRightVDU, 0.8F, 1.0F, TITLE_EVENT_STATUS_IDLE},
	{InitEventRaiseHoloPad, EventRaiseHoloPad, ExitEventRaiseHolopad,			TITLE_TIMER_PanToRightVDU, 0.3F, 0.6F, TITLE_EVENT_STATUS_IDLE},
	{InitEventJudderHoloPad, EventJudderHoloPad, ExitEventJudderHoloPad,			TITLE_TIMER_PanToRightVDU, 0.6F, 0.8F, TITLE_EVENT_STATUS_IDLE},
	{InitEventExpandBike, nullptr, nullptr, TITLE_TIMER_PanToRightVDU, 0.8F, 1.0F, TITLE_EVENT_STATUS_IDLE},

	{InitEventRightVDUPan, EventRightVDUPan, ExitEventVDUPan,	TITLE_TIMER_InterLevelPan, 0.0F, 0.6F, TITLE_EVENT_STATUS_IDLE},
	{InitEventRotateOutRightVDU, EventRotateOutRightVDU, ExitEventRotateOutVDU,	TITLE_TIMER_InterLevelPan, 0.3F, 0.6F, TITLE_EVENT_STATUS_IDLE},
	{InitEventDarkenRoom, EventDarkenRoom, nullptr,				TITLE_TIMER_InterLevelPan, 0.0F, 0.6F, TITLE_EVENT_STATUS_IDLE},
	{InitEventFadeOnHoloLight, EventFadeOnHoloLight, nullptr,		TITLE_TIMER_InterLevelPan, 0.8F, 1.0F, TITLE_EVENT_STATUS_IDLE},
	{InitEventRaiseHoloPad, EventRaiseHoloPad, ExitEventRaiseHolopad,			TITLE_TIMER_InterLevelPan, 0.3F, 0.6F, TITLE_EVENT_STATUS_IDLE},
	{InitEventJudderHoloPad, EventJudderHoloPad, ExitEventJudderHoloPad,			TITLE_TIMER_InterLevelPan, 0.6F, 0.8F, TITLE_EVENT_STATUS_IDLE},
	{InitEventExpandCrystal, nullptr, nullptr, TITLE_TIMER_InterLevelPan, 0.8F, 1.0F, TITLE_EVENT_STATUS_IDLE},

	{InitEventLeftVDUPan, EventLeftVDUPan, ExitEventVDUPan,		TITLE_TIMER_PanToLeftVDU, 0.0F, 1.0F, TITLE_EVENT_STATUS_IDLE},
	{InitEventRotateOutLeftVDU, EventRotateOutLeftVDU, ExitEventRotateOutVDU,	TITLE_TIMER_PanToLeftVDU, 0.0F, 1.0F, TITLE_EVENT_STATUS_IDLE},
	{InitEventDarkenRoom, EventDarkenRoom, nullptr,				TITLE_TIMER_PanToLeftVDU, 0.0F, 1.0F, TITLE_EVENT_STATUS_IDLE},

	{InitEventFadeOffHoloLight, EventFadeOffHoloLight, ExitEventFadeOffHoloLight,				TITLE_TIMER_SwapBikes, 0.0F, 0.25F, TITLE_EVENT_STATUS_IDLE},
	{InitEventFadeOnHoloLight, EventFadeOnHoloLight, nullptr,					TITLE_TIMER_SwapBikes, 0.25F, 0.5F, TITLE_EVENT_STATUS_IDLE},
	{TriggerBikeSpeech, nullptr, nullptr,					TITLE_TIMER_SwapBikes, 1.0F, 1.0F, TITLE_EVENT_STATUS_IDLE},

	{InitEventRightVDUPan, EventRightVDUPan, ExitEventVDUPan,	TITLE_TIMER_Visuals, 0.0F, 1.0F, TITLE_EVENT_STATUS_IDLE},
	{InitEventRotateOutRightVDU, EventRotateOutRightVDU, ExitEventRotateOutVDU,	TITLE_TIMER_Visuals, 0.5F, 1.0F, TITLE_EVENT_STATUS_IDLE},
	{InitEventDarkenRoom, EventDarkenRoom, nullptr,				TITLE_TIMER_Visuals, 0.0F, 1.0F, TITLE_EVENT_STATUS_IDLE},

	{InitEventDiscPan, EventDiscPan, ExitEventDiscPanFromRight,				TITLE_TIMER_PanToDiscsFromVisuals, 0.0F, 1.0F, TITLE_EVENT_STATUS_IDLE},
	{InitEventRotateInRightVDU, EventRotateInRightVDU, nullptr,				TITLE_TIMER_PanToDiscsFromVisuals, 0.0F, 0.5F, TITLE_EVENT_STATUS_IDLE},
	{InitEventLightenRoom, EventLightenRoom, nullptr,							TITLE_TIMER_PanToDiscsFromVisuals, 0.0F, 1.0F, TITLE_EVENT_STATUS_IDLE},

	{InitEventRightVDUPan, EventRightVDUPan, ExitEventVDUPan,	TITLE_TIMER_NormalPanToRightVDU, 0.0F, 1.0F, TITLE_EVENT_STATUS_IDLE},
	{InitEventRotateOutRightVDU, EventRotateOutRightVDU, ExitEventRotateOutVDU,	TITLE_TIMER_NormalPanToRightVDU, 0.5F, 1.0F, TITLE_EVENT_STATUS_IDLE},
	{InitEventDarkenRoom, EventDarkenRoom, nullptr,				TITLE_TIMER_NormalPanToRightVDU, 0.0F, 1.0F, TITLE_EVENT_STATUS_IDLE},

	{InitEventDiscPan, EventDiscPan, ExitEventDiscPanFromRight,				TITLE_TIMER_NormalPanToDiscsFromRight, 0.0F, 1.0F, TITLE_EVENT_STATUS_IDLE},
	{InitEventRotateInRightVDU, EventRotateInRightVDU, nullptr,				TITLE_TIMER_NormalPanToDiscsFromRight, 0.0F, 0.5F, TITLE_EVENT_STATUS_IDLE},
	{InitEventLightenRoom, EventLightenRoom, nullptr,							TITLE_TIMER_NormalPanToDiscsFromRight, 0.0F, 1.0F, TITLE_EVENT_STATUS_IDLE},

	{InitEventFadeOffHoloLight, EventFadeOffHoloLight, ExitEventFadeOffHoloLight,				TITLE_TIMER_LowerHolopad, 0.0F, 0.4F, TITLE_EVENT_STATUS_IDLE},
	{InitEventShrinkBike, nullptr, nullptr,				TITLE_TIMER_LowerHolopad, 0.0F, 0.4F, TITLE_EVENT_STATUS_IDLE},
	{InitEventLowerHoloPad, EventLowerHoloPad, nullptr,						TITLE_TIMER_LowerHolopad, 0.4F, 1.0F, TITLE_EVENT_STATUS_IDLE},

//	{InitEventFadeOnHoloLight, EventFadeOnHoloLight, NULL,					TITLE_TIMER_ExpandObject, 0.0F, 1.0F, TITLE_EVENT_STATUS_IDLE},

	{nullptr, nullptr, nullptr, -1, 0.0F, 0.0F, TITLE_EVENT_STATUS_IDLE},
};

TITLE_EVENT_TIMER Title_Timers[MAXTITLETIMERS] = {

	{0.0F,	0.0F, TITLE_EVENT_TIMER_IDLE, nullptr},		//NULL timer
	{1.5F,	0.0F, TITLE_EVENT_TIMER_IDLE, InitStartDiscPanTimer},		//pan to discs initially
	{1.5F,	0.0F, TITLE_EVENT_TIMER_IDLE, InitRightDiscPanTimer},		//pan to discs from right
	{1.0F,	0.0F, TITLE_EVENT_TIMER_IDLE, InitLeftDiscPanTimer},		//pan to discs from left
	{1.5F,	0.0F, TITLE_EVENT_TIMER_IDLE, InitRightVDUPanTimer},		//pan to right VDU
	{1.5F,	0.0F, TITLE_EVENT_TIMER_IDLE, InitRightVDUPanTimer},		//inter level pan
	{1.0F,	0.0F, TITLE_EVENT_TIMER_IDLE, InitLeftVDUPanTimer},		//pan to left VDU
	{2.0F,	0.0F, TITLE_EVENT_TIMER_IDLE, nullptr},		//swap bikes
	{0.0F,	0.0F, TITLE_EVENT_TIMER_IDLE, ChooseDiscTimer},		//disc choose dummy timer
	{1.0F,	0.0F, TITLE_EVENT_TIMER_IDLE, InitVisualsTimer},		//disc choose dummy timer
	{1.0F,	0.0F, TITLE_EVENT_TIMER_IDLE, ChooseDiscTimer},		//disc choose dummy timer
	{1.0F,	0.0F, TITLE_EVENT_TIMER_IDLE, InitRightVDUPanTimer},		//normal pan right
	{1.0F,	0.0F, TITLE_EVENT_TIMER_IDLE, InitRightDiscPanTimer},		//normal disc pan from right
//	{1.0F,	0.0F, TITLE_EVENT_TIMER_IDLE, InitGeneralTimer},		//swap inter level objects
	{0.75F,	0.0F, TITLE_EVENT_TIMER_IDLE, InitGeneralTimer},		//lower holopad
	{0.5F,	0.0F, TITLE_EVENT_TIMER_IDLE, InitGeneralTimer},		// shrink object
	{0.5F,	0.0F, TITLE_EVENT_TIMER_IDLE, InitGeneralTimer},		// expand object
	{-1.0F, -1.0F, TITLE_EVENT_TIMER_IDLE, nullptr}
};

bool RenderModeSelect( int mode, bool fullscreen, bool vsync )
{
	render_info_t old_info = render_info;
	// this happens if Msg() or something else is called during resize etc...
	if(!render_info.Mode)
		return true;
	render_info.default_mode.h    = render_info.Mode[mode].h;
	render_info.default_mode.w    = render_info.Mode[mode].w;
	render_info.fullscreen        = fullscreen;
	render_info.vsync             = vsync;
	DebugPrintf("2 vsync = %d\n",render_info.vsync);
	if(!render_mode_select( &render_info ))
	{
		DebugPrintf("RenderModeSelect: failed to change mode\n");
		render_info = old_info;
		if(!render_mode_select( &render_info ))
		{
			DebugPrintf("RenderModeSelect: failed to change back\n");
			exit(1);
		}
	}
	if (!InitView())
	{
		Msg("InitView failed.\n");
		return false;
	}

	// set default font scaling by resolution
	TextScaleSlider.value = 1;
	if(render_info.default_mode.w < 1024)
		TextScaleSlider.value = 0;
	else if(render_info.default_mode.w >= 1280)
		TextScaleSlider.value = 2;
	SetTextScale(&TextScaleSlider);

	SetGamePrefs();
	return true;
}

bool RenderModeReset( void )
{
	if(!render_reset( &render_info ))
		return true;
	if (!InitView())
	{
		Msg("InitView failed.\n");
		return false;
	}
	SetGamePrefs();
	return true;
}

/*===================================================================
	Procedure	:		Init Title load in all graphics etc for Titles..
	Output		:		bool true/false
===================================================================*/
bool InitTitle()
{
	framelag = 0;

	if( ! render_info.fullscreen )
		input_grab( false );

	InitModeCase();

	memset(&Names, 0, sizeof(SHORTNAMETYPE) );

	InitFont();

	return true;
}

/*===================================================================
	Procedure	:		Release Tile Screen Graphics etc...
	Input		:		nothing
	Output		:		nothing
===================================================================*/
void
ReleaseTitle(void)
{
	int i;
	DebugPrintf("ReleaseTitle\n");
	for( i = 0; i < NUM_TITLE_LOOPS; i++ )
	{
		StopSfx( TitleLoopId[ i ] );
		TitleLoopId[ i ] = 0;
	}
}

/*===================================================================
	Procedure	:		Set up initail parameters for title room...
	Input		:		nothing
	Output		:		nothing
===================================================================*/
void SetInitialTitleParams()
{
	int i;

	/**********************************************************************************
	Positioning
	**********************************************************************************/

	// Position of point on VDU to home in on
	RightVDU.Look.x = -398.0F; RightVDU.Look.y = 58.0F; RightVDU.Look.z = -7.0F;
	RightVDU.View.x = -640.0F; RightVDU.View.y = 58.0F; RightVDU.View.z = 614.0F;
	RightVDU.Pos.x = -755.0F; RightVDU.Pos.y = -381.0F; RightVDU.Pos.z = 331.0F;
	RightVDU.StartRot = -43.0F;
	RightVDU.EndRot = 21.3F;
	RightVDU.BracketPos.x = -746.0F; RightVDU.BracketPos.y = -383; RightVDU.BracketPos.z = 335;
	RightVDU.BracketStartRot = -41.3F;
	RightVDU.BracketEndRot = 23.0F;

	LeftVDU.Look.x = 278.0F; LeftVDU.Look.y = 91.0F; LeftVDU.Look.z = 0.0F;
	LeftVDU.View.x = 453.0F; LeftVDU.View.y = 91.0F; LeftVDU.View.z = 401.0F;
	LeftVDU.Pos.x = 446.0F; LeftVDU.Pos.y = -348.0F; LeftVDU.Pos.z = 164.0F;
	LeftVDU.StartRot = 240.0F;
	LeftVDU.EndRot = 156.4F;
	LeftVDU.BracketPos.x = 440.0F; LeftVDU.BracketPos.y = -349.0F; LeftVDU.BracketPos.z = 165.0F;
	LeftVDU.BracketStartRot = 259.0F;
	LeftVDU.BracketEndRot = 175.0F;


	//Position of point on discs to home in on
	DiscLookPos.x = 0.0F; DiscLookPos.y = 72.0F; DiscLookPos.z = 0.0F;

	// 'Home' position of camera
	DiscViewPos.x = 131.0F; DiscViewPos.y = 121.0F; DiscViewPos.z = 200.0F;

	StartViewPos.x = 197.0F; StartViewPos.y = 97.0F; StartViewPos.z = 908.0F;
	StartLookPos.x = 57.0F; StartLookPos.y = 0.0F; StartLookPos.z = 0.0F;

	// Initial camera parameters
	View = StartViewPos;
	Look = StartLookPos;
	Up.x = 0.0F; Up.y = 1.0F; Up.z = 0.0F;


	/**********************************************************************************
	Disc Stack
	**********************************************************************************/
	DiscExpand = 3.0F;	// y distance that disc 1 will expand out by
	DiscSpeed = 0.2F; 	// multiplier for disc rotate fn
	DiscWiggleDistance = 4.0F;	// max y amount that discs wiggle by after expanding
	DiscExpandOut = true;
	DiscPauseTime = 0.0F;
	DiscWiggleUp = true;
	CurrentDiscHighlight = -1;
	RotateSetup = false;
	StackStatus = DISC_NOTHING;
	InitialTexturesSet = false;

	for (i=0; i<6; i++)
		Turned[i] = true;


	/**********************************************************************************
	VDU Screen
	**********************************************************************************/
	CurrentVDUHighlight = -1;


	/**********************************************************************************
	Viewpoint movement
	**********************************************************************************/
	CameraStatus = CAMERA_AtStart;
	PanDone = false;


	/***********************
	new text stuff
	************************/
	DrawTextItemBox = false;	//draw the bounding box for VDU text items?
	CurrentScreenPoly = 0;
	LastMenuItem = CurrentMenuItem;


	/***********************
	holo-bike stuff
	************************/
	LinesActive = false;
	CurrentOffset = 0.0F;

	VDU_Ready = false;


	OldSelectedBike = -1;

	HolopadJudderReq = true;

	RoomDarkness = 1.0F;

	CurrentTextures[0] = 1;
	for (i = 1; i < 6; i++)
		CurrentTextures[i] = 0;

	/***********************
	new slider stuff
	***********************/
	for (i=0; i<MAXSLIDERSPERMENU; i++)
		ActiveSliderItem[i].Item = nullptr;


	/**********************
	new highlight stuff
	***********************/

	ResetAllEvents();

	CurrentHighlightItem = 0;

	for (i=0; i < MAXHIGHLIGHTITEMS; i++)
		HighlightItem[ i ] = nullptr;

	LevelDisplayed = false;
	BikerDisplayed = false;

	InitTitleMessaging();

	TitleMessageTimer = 0.0F;

	// team game stuff....
	memset( &PlayerReady, false, sizeof(bool) * MAX_PLAYERS);
	memset( TitleMessage, 0, sizeof(char) * MAXTEXTMSG * TITLE_TEXT_MSGS_STORED);

}

/*===================================================================
	Procedure	:		LoadTitleModels
	Input		:		nothing...
	Output		:		bool true/false
===================================================================*/
bool LoadTitleModels(void)
{
	int i;
	u_int16_t CurrentModel;

	// which set of models do we want to load?
	if ( MyGameStatus == STATUS_BetweenLevels )
	{
		TitleModelSet = InterLevelModelNames;
		HoloScaleLookupTable = InterLevelModelScale;
		HoloModelLookup = InterLevelModelLookup;
	}
	else
	{
		TitleModelSet = TitleModelNames;
		HoloScaleLookupTable = BikeModelScale;
		HoloModelLookup = BikeModelLookup;
	}

	NumTitleModelsToLoad = 15;

	for (i=0; i < NumTitleModelsToLoad; i++)
	{
		BackgroundModel[i] = FindFreeModel();

		if ( BackgroundModel[i] != INDEX_NONE)
		{	CurrentModel = BackgroundModel[i];
			Models[CurrentModel].Flags = MODFLAG_Original;
			Models[CurrentModel].Pos.x = 0.0F;
			Models[CurrentModel].Pos.y = 0.0F;
			Models[CurrentModel].Pos.z = 0.0F;
			Models[CurrentModel].Mat = MATRIX_Identity;
			MatrixTranspose( &Models[CurrentModel].Mat, &Models[CurrentModel].InvMat );

			if ( (CurrentModel == TITLE_MODEL_HoloLight) ||
				(CurrentModel == TITLE_MODEL_Bracket) ||
				(CurrentModel == TITLE_MODEL_MenuTVDummy) )
				Models[CurrentModel].Visible = 0;
			else
				Models[CurrentModel].Visible = 1;

			Models[CurrentModel].Group	= 0;
			Models[CurrentModel].Func	= MODFUNC_Nothing;
			Models[CurrentModel].ModelNum	= i;
		}else
		return false;

	}

	SetInitialTitleParams();

	PlaceObjects();

	TitleInitDone = false;

	// init all holo-object stuff...

	// actual model...
	CurrentHoloModel = INDEX_NONE;

	// scan lines...
	for ( i = 0; i < MAXNUMOF2DPOLYS; i++ )
	{
		BikeLine[ i ] = INDEX_NONE;
	}

	return true;

}

void KillLines(void)
{
	int i;

	if (LinesActive)
	{
		for (i=0; i<CurrentLine; i++)
		{
			if ( BikeLine[ i ] != INDEX_NONE )
			{
				KillUsedPoly( BikeLine[i] );
				BikeLine[ i ] = INDEX_NONE;
			}
		}

		LinesActive = false;
		CurrentLine = 0;
	}

}

#define POINT_TO_PLANE( P, N ) ( (P)->x * (N)->Normal.x + (P)->y * (N)->Normal.y + (P)->z * (N)->Normal.z + ( (N)->Offset) )

/* Slice one mesh of the title holo model with the scan plane and add a line poly for each
   triangle it crosses. True: the poly pool ran out and SetUpLines fails. */
[[gnu::always_inline]] static inline bool SetUpLinesMesh( u_int16_t Model, PLANE & plane, MATRIX & Mat_R, int font, int num_polys, TRIANGLE * poly_ptr, LVERTEX * vertex_ptr )
{
	int poly, edge;
	VECTOR tempv1, tempv2, tempv3;
	VECTOR start, end, IntPoint;
	float point1dist, point2dist, distance2plane;
	int intersection_points;
	VECTOR point[MAXLINES];
	int i;
	float thickness = 3.0F;
	int scanlinenum;
	bool startset, endset;
	float scaleout = 1.01F;

	intersection_points = 0;
	scanlinenum = 0;

	for (poly=0; poly<num_polys; poly++)
	{
		tempv1.x = vertex_ptr[poly_ptr->v1].x;
		tempv1.y = vertex_ptr[poly_ptr->v1].y;
		tempv1.z = vertex_ptr[poly_ptr->v1].z;

		tempv2.x = vertex_ptr[poly_ptr->v2].x;
		tempv2.y = vertex_ptr[poly_ptr->v2].y;
		tempv2.z = vertex_ptr[poly_ptr->v2].z;

		tempv3.x = vertex_ptr[poly_ptr->v3].x;
		tempv3.y = vertex_ptr[poly_ptr->v3].y;
		tempv3.z = vertex_ptr[poly_ptr->v3].z;

		ApplyMatrix( &Mat_R, &tempv1, &tempv1 );
		ApplyMatrix( &Mat_R, &tempv2, &tempv2 );
		ApplyMatrix( &Mat_R, &tempv3, &tempv3 );

		tempv1.x *= HoloModelScale * scaleout;
		tempv1.y *= HoloModelScale * scaleout;
		tempv1.z *= HoloModelScale * scaleout;
		tempv2.x *= HoloModelScale * scaleout;
		tempv2.y *= HoloModelScale * scaleout;
		tempv2.z *= HoloModelScale * scaleout;
		tempv3.x *= HoloModelScale * scaleout;
		tempv3.y *= HoloModelScale * scaleout;
		tempv3.z *= HoloModelScale * scaleout;

		startset = false;
		endset = false;

		for (edge = 0; edge < 3; edge++)
		{
			switch (edge)
			{
			case 0:
				start.x = tempv1.x;
				start.y = tempv1.y;
				start.z = tempv1.z;
				end.x = tempv2.x;
				end.y = tempv2.y;
				end.z = tempv2.z;
				break;
			case 1:
				start.x = tempv2.x;
				start.y = tempv2.y;
				start.z = tempv2.z;
				end.x = tempv3.x;
				end.y = tempv3.y;
				end.z = tempv3.z;
				break;
			case 2:
				start.x = tempv3.x;
				start.y = tempv3.y;
				start.z = tempv3.z;
				end.x = tempv1.x;
				end.y = tempv1.y;
				end.z = tempv1.z;
				break;
			}

			point1dist = POINT_TO_PLANE( &start, &plane );
			point2dist = POINT_TO_PLANE( &end, &plane );

			if (!(((point1dist > 0.0F) && (point2dist > 0.0F)) || ((point1dist < 0.0F) && (point2dist < 0.0F))))
			{	//store points of intersection here...
				distance2plane = (point1dist / (point1dist - point2dist));

				IntPoint.x = start.x + ( distance2plane * (end.x - start.x ) );
				IntPoint.y = start.y + ( distance2plane * (end.y - start.y ) );
				IntPoint.z = start.z + ( distance2plane * (end.z - start.z ) );

				point[intersection_points++] = IntPoint;

				if (!startset)
				{	scanline[scanlinenum].start = IntPoint;
					startset = true;
				}else
				{
					scanline[scanlinenum].end = IntPoint;
					endset = true;
				}

			}
		}

		scanline[scanlinenum].poly = *poly_ptr;

		if ((startset) && (endset))
			scanlinenum++;

		poly_ptr++;
	}
	for (i=0; i<scanlinenum; i++)
	{

		BikeLine[CurrentLine] = FindFreePoly();

		if( BikeLine[CurrentLine] != INDEX_NONE )
		{
			LinesActive = true;

			Polys[ BikeLine[CurrentLine] ].Col1.R = 255;
			Polys[ BikeLine[CurrentLine] ].Col1.G = 255;
			Polys[ BikeLine[CurrentLine] ].Col1.B = 255;
			Polys[ BikeLine[CurrentLine] ].Col2.R = 255;
			Polys[ BikeLine[CurrentLine] ].Col2.G = 255;
			Polys[ BikeLine[CurrentLine] ].Col2.B = 255;
			Polys[ BikeLine[CurrentLine] ].Col3.R = 255;
			Polys[ BikeLine[CurrentLine] ].Col3.G = 255;
			Polys[ BikeLine[CurrentLine] ].Col3.B = 255;
			Polys[ BikeLine[CurrentLine] ].Col4.R = 255;
			Polys[ BikeLine[CurrentLine] ].Col4.G = 255;
			Polys[ BikeLine[CurrentLine] ].Col4.B = 255;
			Polys[ BikeLine[CurrentLine] ].Trans1 = 255;
			Polys[ BikeLine[CurrentLine] ].Trans2 = 255;
			Polys[ BikeLine[CurrentLine] ].Trans3 = 255;
			Polys[ BikeLine[CurrentLine] ].Trans4 = 255;
			Polys[ BikeLine[CurrentLine] ].Scale = 0.0F;
			Polys[ BikeLine[CurrentLine] ].Flags = POLY_FLAG_NOTHING;
			Polys[ BikeLine[CurrentLine] ].Frm_Info = &Title_Fonts_Header;
			Polys[ BikeLine[CurrentLine] ].Frame = TextLookup[font][1];

			Polys[ BikeLine[CurrentLine] ].Pos1.x = Models[Model].Pos.x + (scanline[i].start.x - plane.Normal.x * (thickness / 2.0F));
			Polys[ BikeLine[CurrentLine] ].Pos1.y = Models[Model].Pos.y + (scanline[i].start.y - plane.Normal.y * (thickness / 2.0F));
			Polys[ BikeLine[CurrentLine] ].Pos1.z = Models[Model].Pos.z + (scanline[i].start.z - plane.Normal.z * (thickness / 2.0F));
			Polys[ BikeLine[CurrentLine] ].Pos4.x = Models[Model].Pos.x + (scanline[i].end.x - plane.Normal.x * (thickness / 2.0F));
			Polys[ BikeLine[CurrentLine] ].Pos4.y = Models[Model].Pos.y + (scanline[i].end.y - plane.Normal.y * (thickness / 2.0F));
			Polys[ BikeLine[CurrentLine] ].Pos4.z = Models[Model].Pos.z + (scanline[i].end.z - plane.Normal.z * (thickness / 2.0F));
			Polys[ BikeLine[CurrentLine] ].Pos3.x = Models[Model].Pos.x + (scanline[i].end.x + plane.Normal.x * (thickness / 2.0F));
			Polys[ BikeLine[CurrentLine] ].Pos3.y = Models[Model].Pos.y + (scanline[i].end.y + plane.Normal.y * (thickness / 2.0F));
			Polys[ BikeLine[CurrentLine] ].Pos3.z = Models[Model].Pos.z + (scanline[i].end.z + plane.Normal.z * (thickness / 2.0F));
			Polys[ BikeLine[CurrentLine] ].Pos2.x = Models[Model].Pos.x + (scanline[i].start.x + plane.Normal.x * (thickness / 2.0F));
			Polys[ BikeLine[CurrentLine] ].Pos2.y = Models[Model].Pos.y + (scanline[i].start.y + plane.Normal.y * (thickness / 2.0F));
			Polys[ BikeLine[CurrentLine] ].Pos2.z = Models[Model].Pos.z + (scanline[i].start.z + plane.Normal.z * (thickness / 2.0F));

			AddPolyToTPage( BikeLine[CurrentLine], GetTPage( *Polys[ BikeLine[CurrentLine] ].Frm_Info, (int16_t) Polys[ BikeLine[CurrentLine] ].Frame ) );

			CurrentLine++;
		}
		else
			return true;
	}

	return false;
}

bool SetUpLines (u_int16_t Model, PLANE plane, VECTOR *rot)
{
	int num_polys;
	TRIANGLE *poly_ptr;
	LVERTEX *vertex_ptr;
	int font;
	MXALOADHEADER	* mxaheader;
	MXLOADHEADER	* mxheader;
	int Group, Mesh;
	MATRIX Mat_R;

	font = GetScreenFont(FONT_Large);

	BuildRotMatrix(rot->x, rot->y, rot->z, &Mat_R);

	if ( TitleModelSet[ Model ].DoIMorph )
	{
		mxaheader = &MxaModelHeaders[ Models[Model].ModelNum];

		for( Group = 0; Group < mxaheader->num_groups; Group++ )
		{
			for( Mesh = 0; Mesh < mxaheader->Group[ Group ].num_meshes; Mesh++ )
			{

				num_polys = mxaheader->Group[Group].num_polys_per_mesh[Mesh];
				poly_ptr = mxaheader->Group[Group].poly_ptr[Mesh];
				vertex_ptr = mxaheader->Group[Group].originalVerts[Mesh];

				if( SetUpLinesMesh( Model, plane, Mat_R, font, num_polys, poly_ptr, vertex_ptr ) )
					return false;
			}

		}
	}else
	{
		mxheader = &ModelHeaders[ Models[Model].ModelNum];

		for( Group = 0; Group < mxheader->num_groups; Group++ )
		{
			for( Mesh = 0; Mesh < mxheader->Group[ Group ].num_meshes; Mesh++ )
			{

				num_polys = mxheader->Group[Group].num_polys_per_mesh[Mesh];
				poly_ptr = mxheader->Group[Group].poly_ptr[Mesh];
				vertex_ptr = mxheader->Group[Group].originalVerts[Mesh];

				if( SetUpLinesMesh( Model, plane, Mat_R, font, num_polys, poly_ptr, vertex_ptr ) )
					return false;
			}

		}
	}

	return true;
}

/*===================================================================
	Procedure	:		Place title room objects into their correct positions
	Input		:		nothing
	Output		:		nothing
===================================================================*/
void PlaceObjects(void)
{

	VECTOR Mtop, Mbot, Discs;
	int i;
	MATRIX Mat_R;

	Mtop.x = 0.0F; Mtop.y = 220.0F; Mtop.z = -158.0F;
	Mbot.x = 0.0F; Mbot.y = 35.0F; Mbot.z = -100.0F;
	CurrentVDUPos = RightVDU.Pos;
	VDUrot = RightVDU.StartRot;

	Models[BackgroundModel[TITLE_MODEL_Mtop]].Pos = Mtop;
	Models[BackgroundModel[TITLE_MODEL_Mbot]].Pos = Mbot;
	Models[BackgroundModel[TITLE_MODEL_VDU]].Pos = CurrentVDUPos;
	Models[BackgroundModel[TITLE_MODEL_Bracket]].Pos = RightVDU.BracketPos;
	BracketRot = RightVDU.BracketStartRot;


	Models[BackgroundModel[TITLE_MODEL_Holopad]].Pos.x = Holopad.x;
	Models[BackgroundModel[TITLE_MODEL_Holopad]].Pos.y = Holopad.y - HolopadRange;
	Models[BackgroundModel[TITLE_MODEL_Holopad]].Pos.z = Holopad.z;

	BikePos.x = -501.0F;
	BikePos.y = Holopad.y + 100.0F;
	BikePos.z = Holopad.z;


	Models[BackgroundModel[TITLE_MODEL_HoloLight]].Pos.x = Holopad.x;
	Models[BackgroundModel[TITLE_MODEL_HoloLight]].Pos.y = Holopad.y - 2.0F;
	Models[BackgroundModel[TITLE_MODEL_HoloLight]].Pos.z = Holopad.z;


	OrigPos[TITLE_MODEL_Mtop] = Mtop;
	OrigPos[TITLE_MODEL_Mbot] = Mbot;

	for (i=0; i<=5; i++)
	{	Discs.x = 0.0F; Discs.y = (float)(i) * 28; Discs.z = -70.0F;
		Models[BackgroundModel[5 - i]].Pos = Discs;
		OrigPos[5 - i] = Discs;
	}

	stackpos[0] = Models[BackgroundModel[TITLE_MODEL_Mtop]].Pos;
	stackpos[1] = Models[BackgroundModel[TITLE_MODEL_Disc1]].Pos;
	stackpos[2] = Models[BackgroundModel[TITLE_MODEL_Disc2]].Pos;
	stackpos[3] = Models[BackgroundModel[TITLE_MODEL_Disc3]].Pos;
	stackpos[4] = Models[BackgroundModel[TITLE_MODEL_Disc4]].Pos;
	stackpos[5] = Models[BackgroundModel[TITLE_MODEL_Disc5]].Pos;
	stackpos[6] = Models[BackgroundModel[TITLE_MODEL_Disc6]].Pos;
	stackpos[7] = Models[BackgroundModel[TITLE_MODEL_Mbot]].Pos;

	// build rotate matrix...
	BuildRotMatrix(0.0F, VDUrot, 0.0F, &Mat_R);

	// rotate vdu...
	Models[BackgroundModel[TITLE_MODEL_VDU]].Mat = Mat_R;
	MatrixTranspose(&Mat_R, &Models[BackgroundModel[TITLE_MODEL_VDU]].InvMat);

	BuildRotMatrix(0.0F, BracketRot, 0.0F, &Mat_R);

	// rotate vdu...
	Models[BackgroundModel[TITLE_MODEL_Bracket]].Mat = Mat_R;
	MatrixTranspose(&Mat_R, &Models[BackgroundModel[TITLE_MODEL_Bracket]].InvMat);


	// build rotate matrix for holopad & light...
	HoloRotx = -6.0F; HoloRoty = 0.0F; HoloRotz = 3.0F;
	BuildRotMatrix(HoloRotx, HoloRoty, HoloRotz, &Mat_R);
	Models[BackgroundModel[TITLE_MODEL_Holopad]].Mat = Mat_R;
	MatrixTranspose(&Mat_R, &Models[BackgroundModel[TITLE_MODEL_Holopad]].InvMat);

	HoloLightBrightness = 0.0F;

	RotateDiscStack(MaxStackTheta);
}

/*===================================================================
	Procedure	:		Expand / Contract discs, according to DiscExpandOut
	Input		:		nothing...
	Output		:		nothing...
===================================================================*/
void ExpandDiscs(void)
{

	int i, CurrentDisc;
	float dy;
	float *currentY;

	dy = 0.3F * framelag;

	for (i = 0; i <= 6; i++)
	{
		CurrentDisc = i;
		currentY = &Models[BackgroundModel[CurrentDisc]].Pos.y;
		if (DiscExpandOut)
			*currentY -= (dy * (i + 1) * 3.0F);
		else
			*currentY += (dy * (i + 1));
	}

	if ((DiscExpandOut) && (Models[BackgroundModel[TITLE_MODEL_Disc1]].Pos.y < (OrigPos[TITLE_MODEL_Disc1].y - DiscExpand)))
	{	for (i = 0; i <= 6; i++)
		{	CurrentDisc = i;
			Models[BackgroundModel[CurrentDisc]].Pos.y = (OrigPos[CurrentDisc].y - DiscExpand * (i + 1));
			StackY[i] = Models[BackgroundModel[CurrentDisc]].Pos.y;
		}
		DiscExpandOut = false;
		StackStatus = DISC_WIGGLE;
	}

	if ((!DiscExpandOut) && (Models[BackgroundModel[TITLE_MODEL_Disc1]].Pos.y > OrigPos[TITLE_MODEL_Disc1].y))
	{	for (i = 0; i <= 6; i++)
		{	CurrentDisc = i;
			Models[BackgroundModel[CurrentDisc]].Pos.y = OrigPos[CurrentDisc].y;
		}
		StackStatus = DISC_NOTHING;
		DiscExpandOut = true;
		RotateSetup = false;
	}
}

/*===================================================================
	Procedure	:		Wiggle all discs along the y axis after expanding...
	Input		:		nothing
	Output		:		nothing
===================================================================*/
void WiggleDiscs(void)
{
	int i;

	DiscPauseTime += (framelag / (0.05F * 60.0F));

	if (DiscPauseTime >= 1.0F)
	{	DiscWiggleUp = (!DiscWiggleUp);
		DiscPauseTime = 0.0F;
		DiscWiggleDistance -= 1.0F;
		if (DiscWiggleDistance < 0.0F)
			DiscWiggleDistance = 0.0F;
	}

	for (i=0; i<=6; i++)
	{	if (DiscWiggleUp)
			Models[BackgroundModel[i]].Pos.y = StackY[i] + 0.143F * (i + 1) * DiscWiggleDistance;	//0.143 = 1/7
		else
			Models[BackgroundModel[i]].Pos.y = StackY[i];
	}

	if (DiscWiggleDistance <= 0.0F)
	{	DiscWiggleDistance = 0.0F;
		StackStatus = DISC_ROTATE;
	}

}


/*===================================================================
	Procedure	:		Get a random speed for a disc
	Input		:		disc number...
	Output		:		nothing...
===================================================================*/
void SetUpRotate(int disc)
{
	float rnd;

	rot[disc] = 0.0F; RotWiggle[disc] = 0; RotPause[disc] = 0.0F;
	Turned[disc] = !Turned[disc]; LastTurned[disc] = !Turned[disc];
	rnd	= (float)Random_Range(2000);
	if (rnd > 1000.0F)
	{	rnd = 1000.0F - rnd;
		rotspeed[disc] = rnd/1000.0F - 1.0F;
	}else{
		rotspeed[disc] = 1.0F + rnd/1000.0F;
	}

}

/*===================================================================
	Procedure	:		Get next "judder" amount for a disc (after disc has rotated)
	Input		:		disc number
	Output		:		nothing
===================================================================*/
void DiscJudder(int disc)
{
	float angle;
	float clockwise;;

	if (rot[disc] == 180)
		clockwise = 1.0F;
	else
		clockwise = -1.0F;

	RotPause[disc] += (framelag / (0.05F * 60.0F));

	if (RotPause[disc] >= 1.0F)
	{	RotWiggle[disc]++;
		if (RotWiggle[disc] > (Judders - 1))
			RotWiggle[disc] = (Judders - 1);
		RotPause[disc] = 0.0F;
	}

	angle = clockwise * JudderAngle[RotWiggle[disc]];

	if (Turned[disc])
		angle += 180.0F;

	BuildRotMatrix(0.0F, angle, 0.0F, &Models[BackgroundModel[disc]].Mat);
	MatrixTranspose(&Models[BackgroundModel[disc]].Mat, &Models[BackgroundModel[disc]].InvMat);

}

/*===================================================================
	Procedure	:		RotateDiscs
	Input		:		disc number, OneOnly: RotateDisc::All ( all discs )
											  RotateDisc::DifficultyForward
											  RotateDisc::DifficultyBack
	Output		:		nothing...
===================================================================*/
void RotateDiscs(int disc, RotateDisc OneOnly)
{
	float angleoffset, viewangle, x, y;

	x = View.x;
	y = -70.0F - View.z;

	viewangle = -(float)ATAND ( y, x);

	rot[disc] += ( (framelag/ (rotspeed[disc] * DiscSpeed * 60.0F)) * 180.0F);

	if (rot[disc] >= 180.0F)
		rot[disc] = 180.0F;
	if (rot[disc] <= -180.0F)
		rot[disc] = -180.0F;

	if (Turned[disc] != LastTurned[disc])
	{	if ( (rot[disc] >= viewangle) || (rot[disc] <= (viewangle - 180.0F)) )
		{
			switch ( OneOnly )
			{
			case RotateDisc::All:
				PolyAnim[disc]->newframe = CurrentTextures[disc];
				break;
			case RotateDisc::DifficultyForward:
				PolyAnim[disc]->newframe = PolyAnim[disc]->currentframe + 2;
				if (PolyAnim[disc]->newframe > 11)
					PolyAnim[disc]->newframe = 5;
				CurrentTextures[disc] = PolyAnim[disc]->newframe - 1;
				break;
			case RotateDisc::DifficultyBack:
				PolyAnim[disc]->newframe = PolyAnim[disc]->currentframe - 2;
				if (PolyAnim[disc]->newframe < 5)
					PolyAnim[disc]->newframe = 11;
				CurrentTextures[disc] = PolyAnim[disc]->newframe - 1;
				break;
			}
			Turned[disc] = (!Turned[disc]);
		}
	}

	if ((rot[disc] != 180.0F) && (rot[disc] != -180.0F))
	{ 	if (Turned[disc])
			angleoffset = 180.0F;
		else
			angleoffset = 0.0F;

		BuildRotMatrix(0.0F, rot[disc] + angleoffset, 0.0F, &Models[BackgroundModel[disc]].Mat);
		MatrixTranspose(&Models[BackgroundModel[disc]].Mat, &Models[BackgroundModel[disc]].InvMat);
	}else
	DiscJudder(disc);
}

/*===================================================================
	Procedure	:		step through complete disc rotation sequence for all discs...
	Input		:		nothing
	Output		:		nothing
===================================================================*/
void RotateAllDiscs(void)
{

	int i, count;
	static bool onceonly = false;


	switch (StackStatus)
	{
	case DISC_EXPAND:
		if ( !onceonly )
		{
			PlaySfx( SFX_StakAnimates, 1.0F );
			onceonly = true;
		}
		SetTextures(CurrentMenu);
		ExpandDiscs();
		break;
	case DISC_WIGGLE:
		WiggleDiscs();
		break;
	case DISC_ROTATE:
		if (!RotateSetup)
		{	for (i = 0; i <=5; i++)
				SetUpRotate(i);
			RotateSetup = true;
		}

		for (i=0; i<=5; i++)
			RotateDiscs(i, RotateDisc::All );

		count = 0;
		for (i = 0; i <= 5; i++)
		{	if (RotWiggle[i] == (Judders - 1))
				count++;
		}
		if (count == 6)
		{	StackStatus = DISC_RETRACT;
		}
		break;
	case DISC_RETRACT:
		ExpandDiscs();
		break;
	case DISC_NOTHING:
		StackMode = DISC_MODE_NONE;
		DiscWiggleDistance = 4.0F;
		onceonly = false;
	}

}


/*===================================================================
	Procedure	:		step through complete disc rotation sequence for one disc...
	Input		:		nothing
	Output		:		nothing
===================================================================*/
void RotateOneDisc(int disc)
{

	static bool onceonly = false;

	switch (StackStatus)
	{
	case DISC_EXPAND:
		if ( !onceonly )
		{
			PlaySfx( SFX_StakAnimates, 1.0F );
			onceonly = true;
		}
		ExpandDiscs();
		break;
	case DISC_WIGGLE:
		WiggleDiscs();
		break;
	case DISC_ROTATE:
		if (!RotateSetup)
			SetUpRotate(disc);
		RotateSetup = true;

		RotateDiscs(disc, DifficultyDir );

		if (RotWiggle[disc] == (Judders - 1))
			StackStatus = DISC_RETRACT;

		break;
	case DISC_RETRACT:
		ExpandDiscs();
		break;
	case DISC_NOTHING:
		StackMode = DISC_MODE_NONE;
		DiscWiggleDistance = 4.0F;
		onceonly = false;
		break;
	}
}


void MorphHoloLight(void)
{
	int i;
	float intensity;
	static float theta = 0.0F;
	u_int16_t Model = BackgroundModel[TITLE_MODEL_HoloLight];

	theta += (float)((framelag/(0.75F * 60.0F)) * 90.0F);

	if (theta > 360.0F)
		theta -= 360.0F;

	for (i=0; i<24; i++)
	{
		intensity = 1.0F - (((float)SIND(theta + (i * 15)) + 1.0F)/2.0F * 0.4F) * 2.0f; // methods: final *2.0f added to increase affect of light pulse
		TintOneVertex( Model, 0, 0, HoloTintVerts[i], intensity, intensity, intensity, 1.0F );
	}
}

void RotateHoloLight(void)
{
	MATRIX Mat_Rx, Mat_Ry, Mat_Rz, Mat_temp, Mat_res;

	HoloRoty += 0.75F * framelag;

	if (HoloRoty > 360.0F)
		HoloRoty -= 360.0F;

	BuildRotMatrix(HoloRotx, 0.0F, 0.0F, &Mat_Rx);
	BuildRotMatrix(0.0F, HoloRoty, 0.0F, &Mat_Ry);
	BuildRotMatrix(0.0F, 0.0F, HoloRotz, &Mat_Rz);

	MatrixMultiply(&Mat_Rz, &Mat_Ry, &Mat_temp);
	MatrixMultiply(&Mat_Rx, &Mat_temp, &Mat_res);


	Models[BackgroundModel[TITLE_MODEL_HoloLight]].Mat = Mat_res;
	MatrixTranspose(&Mat_res, &Models[BackgroundModel[TITLE_MODEL_HoloLight]].InvMat);

}

void PulsateVDU(void)
{
	static float theta = 0.0F;
	float tintamount;
	int RightVertices[4] = {12, 13, 14, 15};
	int LeftVertices[4] = {8, 9, 10, 11};
	int *UseThese;
	int i;

	if (CameraStatus == CAMERA_AtRightVDU)
		UseThese = RightVertices;
	else
		UseThese = LeftVertices;

	theta += (float)((framelag/(1.0 * 60.0F)) * 90.0F);

	if (theta > 360.0F)
		theta -= 360.0F;

	for (i=0; i<4; i++)
	{
		tintamount = 1.0F - (((float)SIND(theta + i * 90.0F) + 1.0F)/2.0F * 0.6F);
		TintOneVertex( BackgroundModel[TITLE_MODEL_VDU], 0, 1, UseThese[i], tintamount,tintamount,tintamount, 1.0F );
	}
}

void KillHoloModel( void );
void LoadHoloModel( u_int16_t model );
void ScaleHoloModel( float scale );
void ShowHoloModel( u_int16_t model );
void ProcessHoloModel( void );

QuickStartMode QuickStart = QuickStartMode::None;

bool RenderCurrentMenu(void) // this renders broken main menu
{
	u_int16_t	group;

	/* The model bucket filters on Models[].Visible, which the title
	 * toggles without creating or killing models (save-game TV, holo
	 * pad): rebuild it every menu frame, as the game camera does. */
	ModelVisCache_NewFrame();

	Build_View();
	CurrentCamera.View = view;

	if (!FSSetView(&view))
	{
		Msg( "DisplayTitle() : SetMatrix failed\n" );
		return false;
	}

	if(!FSSetViewPort(&CurrentCamera.Viewport))
	{
#ifdef DEBUG_VIEWPORT
		SetViewportError( "DisplayTitle", &CurrentCamera.Viewport );
#else
		Msg( "DisplayTitle() : SetViewport failed\n" );
#endif
		return false;
	}

	if (ClearBuffers() != true )
	{
		Msg( "DisplayTitle() : ClearBuffers failed\n" );
		return false;
	}

	// reset all the normal execute status flags...
	set_normal_states();

	if( !ModelDisp( 0, TitleModelSet ) )
	{
		return false;
	}

	// set all the Translucent execute status flags...
	set_alpha_states();

	// display clipped translucencies
	/*===================================================================
		Display 0 Clipped Non Faceme Transluecent Polys
	===================================================================*/

	if( !DisplayGroupClippedPolys( &RenderBufs[ 2 ], 0 ) )
		return false;

	/*===================================================================
	Display 0 Clipped Faceme Transluecent Polys
	===================================================================*/

	if( !DisplayGroupClippedFmPolys( &RenderBufs[ 2 ], 0 ) )
		return false;

	ExecuteTransExe( 0 );
	ExecuteTransExeUnclipped( 0 );

	/*===================================================================
		Display Non 0 Clipped Faceme Transluecent Polys
	===================================================================*/

	if( !DisplayGroupUnclippedFmPolys( &RenderBufs[ 2 ] ) )
		return false;

	/*===================================================================
	Display Non 0 Clipped Non Faceme Transluecent Polys
	===================================================================*/
	if( !DisplayGroupUnclippedPolys( &RenderBufs[ 2 ] ) )
		return false;

	/*===================================================================
		Display Transluecent Screen Polys
	===================================================================*/

	if( !DisplayNonSolidScrPolys( &RenderBufs[ 3 ] ) )
		return false;

	//
	// turn off transparency mode
	//

	set_normal_states();

	/*===================================================================
		Display Solid Screen Polys
	===================================================================*/

	if( !DisplaySolidScrPolys( &RenderBufs[ 3 ] ) )
		return false;

	/*===================================================================
	Display Opaque Lines
	===================================================================*/
	group = INDEX_NONE;

	ExecuteLines( group, &RenderBufs[ 0 ] );

	/*===================================================================
	Display Solid Lines
	===================================================================*/
	group = INDEX_NONE;

	ExecuteLines( group, &RenderBufs[ 0 ] );

	return true;
}

#ifdef __3DS__
/* The title never draws on the bottom screen except here: the text editor
 * typing a lobby or team-screen message, and the frames after it closes,
 * which clear its last image. Its polys are queued after both eyes' top
 * passes, so only this bottom pass draws them; c3d_hud_begin_bottom draws
 * the bottom screen at most once a frame. */
static void DrawTitleTextEditor( void )
{
	ScrPolySetRouteBottom( true );
	platform_text_editor_draw();
	ScrPolySetRouteBottom( false );
	if ( c3d_hud_begin_bottom() )
	{
		ScrPolySetDisplayMode( 2 );
		set_alpha_states();
		DisplayNonSolidScrPolys( &RenderBufs[ 3 ] );
		set_normal_states();
		DisplaySolidScrPolys( &RenderBufs[ 3 ] );
		ScrPolySetDisplayMode( 0 );
		c3d_hud_end_bottom();
	}
}
#endif

/* ---- update menu ------------------------------------------------------- */

/* MENUITEM flags drive cursor navigation. The live TEXTINFO copies are not
 * touched here: VduClear() frees them without clearing the menu's pointers,
 * so writing through Item->TextInfo[] would be a use-after-free. */
static void UpdateSetAction( int index, bool selectable )
{
	MENUITEM * item = & MENU_NEW_Update.Item[index];
	if( selectable )
		item->highlightflags &= ~TEXTFLAG_Unselectable;
	else
		item->highlightflags |= TEXTFLAG_Unselectable;
}

static void UpdateMenuRefresh( void )
{
	UpdateState state = update_state();
	const bool busy = update_busy();
	bool primary = false;
	bool secondary = false;

	UpdateDetailText[0] = 0;

	if( state == UpdateState::UpdateAvailable && busy )
	{
		snprintf( UpdateTitleText, sizeof( UpdateTitleText ), "starting update" );
		snprintf( UpdateStatusText, sizeof( UpdateStatusText ), "preparing download..." );
		UpdatePrimaryText[0] = 0;
		UpdateSecondaryText[0] = 0;
	}
	else switch( state )
	{
	case UpdateState::UpdateAvailable:
	{
		snprintf( UpdateTitleText, sizeof( UpdateTitleText ), "update available" );
		if( update_version_text()[0] )
			snprintf( UpdateStatusText, sizeof( UpdateStatusText ), "version %s is ready", update_version_text() );
		else
			snprintf( UpdateStatusText, sizeof( UpdateStatusText ), "a newer build is ready" );
		snprintf( UpdatePrimaryText, sizeof( UpdatePrimaryText ), "install now" );
		snprintf( UpdateSecondaryText, sizeof( UpdateSecondaryText ), "not now" );
		/* The update needs room for the download AND for the installed title
		 * (the install writes the new one over the old), so say how much
		 * free space the card needs before the download starts. */
		uint64_t size = update_artifact_size();
		if( size != 0 )
			snprintf( UpdateDetailText, sizeof( UpdateDetailText ), "keep %u MB free on the SD card",
				(unsigned) ( ( size * 2 ) / ( 1024 * 1024 ) + 1 ) );
		else
			snprintf( UpdateDetailText, sizeof( UpdateDetailText ), "installs over this title" );
		primary = true;
		secondary = true;
		break;
	}

	case UpdateState::Downloading:
	{
		uint64_t done = 0, total = 0;
		update_progress( & done, & total );
		if( total != 0 )
		{
			/* No 64-bit divide: on the ARM11 that is a runtime helper (AGENTS.md
			 * R11). The CIA is far below 4 GB, so the counts go to 32 bits and
			 * the percentage through float, which the VFP does in hardware.
			 * 100% is only ever shown once the last byte is in. */
			const uint32_t got = (uint32_t) done;
			const uint32_t all = (uint32_t) total;
			int percent = 100;
			if( got < all )
			{
				percent = (int) ( 100.0F * ( (float) got / (float) all ) );
				percent = percent > 99 ? 99 : percent;
			}
			snprintf( UpdateStatusText, sizeof( UpdateStatusText ), "downloading %d%%", percent );
		}
		else
			snprintf( UpdateStatusText, sizeof( UpdateStatusText ), "downloading..." );
		snprintf( UpdateTitleText, sizeof( UpdateTitleText ), "downloading update" );
		UpdatePrimaryText[0] = 0;
		snprintf( UpdateSecondaryText, sizeof( UpdateSecondaryText ), "cancel" );
		snprintf( UpdateDetailText, sizeof( UpdateDetailText ), "cancel keeps your version" );
		secondary = true;
		break;
	}

	case UpdateState::Installing:
		snprintf( UpdateTitleText, sizeof( UpdateTitleText ), "installing update" );
		snprintf( UpdateStatusText, sizeof( UpdateStatusText ), "writing the new version..." );
		UpdatePrimaryText[0] = 0;
		UpdateSecondaryText[0] = 0;
		snprintf( UpdateDetailText, sizeof( UpdateDetailText ), "do not turn off the power" );
		break;

	case UpdateState::ReadyToRelaunch:
		snprintf( UpdateTitleText, sizeof( UpdateTitleText ), "update installed" );
		snprintf( UpdateStatusText, sizeof( UpdateStatusText ), "restart to finish" );
		snprintf( UpdatePrimaryText, sizeof( UpdatePrimaryText ), "restart now" );
		UpdateSecondaryText[0] = 0;
		snprintf( UpdateDetailText, sizeof( UpdateDetailText ), "restart to use the new version" );
		primary = true;
		break;

	case UpdateState::Failed:
		snprintf( UpdateTitleText, sizeof( UpdateTitleText ), "update failed" );
		snprintf( UpdateStatusText, sizeof( UpdateStatusText ), "%s",
			update_error_text()[0] ? update_error_text() : "could not install the update" );
		snprintf( UpdatePrimaryText, sizeof( UpdatePrimaryText ), "retry" );
		snprintf( UpdateSecondaryText, sizeof( UpdateSecondaryText ), "back" );
		/* The install writes the new title over the old one, so a card that
		 * is nearly full fails there. The library's own space check cannot
		 * see the free space on a 3DS (statvfs reports 0), so say what the
		 * player should do. */
		if( update_failure() == UpdateFailure::Install )
			snprintf( UpdateDetailText, sizeof( UpdateDetailText ), "the sd card may be full" );
		else if( update_failure() == UpdateFailure::NoSpace )
			snprintf( UpdateDetailText, sizeof( UpdateDetailText ), "free up space on the sd card" );
		else
			snprintf( UpdateDetailText, sizeof( UpdateDetailText ), "check again, or go back" );
		primary = true;
		secondary = true;
		break;

	case UpdateState::Cancelled:
		snprintf( UpdateTitleText, sizeof( UpdateTitleText ), "update cancelled" );
		snprintf( UpdateStatusText, sizeof( UpdateStatusText ), "nothing was changed" );
		snprintf( UpdatePrimaryText, sizeof( UpdatePrimaryText ), "retry" );
		snprintf( UpdateSecondaryText, sizeof( UpdateSecondaryText ), "back" );
		snprintf( UpdateDetailText, sizeof( UpdateDetailText ), "check again, or go back" );
		primary = true;
		secondary = true;
		break;

	case UpdateState::Checking:
		snprintf( UpdateTitleText, sizeof( UpdateTitleText ), "checking for updates" );
		snprintf( UpdateStatusText, sizeof( UpdateStatusText ), "looking for a newer version..." );
		UpdatePrimaryText[0] = 0;
		snprintf( UpdateSecondaryText, sizeof( UpdateSecondaryText ), "back" );
		snprintf( UpdateDetailText, sizeof( UpdateDetailText ), "no download has started" );
		secondary = true;
		break;

	case UpdateState::UpToDate:
		snprintf( UpdateTitleText, sizeof( UpdateTitleText ), "up to date" );
		snprintf( UpdateStatusText, sizeof( UpdateStatusText ), "version %s",
			FORSAKEN_PRODUCT_VERSION_STRING );
		UpdatePrimaryText[0] = 0;
		snprintf( UpdateSecondaryText, sizeof( UpdateSecondaryText ), "back" );
		secondary = true;
		break;

	case UpdateState::Idle:
		snprintf( UpdateTitleText, sizeof( UpdateTitleText ), "preparing update" );
		snprintf( UpdateStatusText, sizeof( UpdateStatusText ), "starting the update checker..." );
		UpdatePrimaryText[0] = 0;
		snprintf( UpdateSecondaryText, sizeof( UpdateSecondaryText ), "back" );
		secondary = true;
		break;

	case UpdateState::Unavailable:
	default:
		snprintf( UpdateTitleText, sizeof( UpdateTitleText ), "update unavailable" );
		snprintf( UpdateStatusText, sizeof( UpdateStatusText ), "the updater is not running" );
		UpdatePrimaryText[0] = 0;
		snprintf( UpdateSecondaryText, sizeof( UpdateSecondaryText ), "back" );
		snprintf( UpdateDetailText, sizeof( UpdateDetailText ), "you can still play normally" );
		secondary = true;
		break;
	}

	UpdateSetAction( 2, primary );
	UpdateSetAction( 3, secondary );

	/* Fade the text up once the panel has landed. The ramp runs while the
	 * camera is at the VDU, which is exactly when the text is on screen. */
	if( VDU_Ready && ( CameraStatus == CAMERA_AtRightVDU || CameraStatus == CAMERA_AtLeftVDU ) )
	{
		if( Title_TextFade < 1.0F )
		{
			Title_TextFade += framelag / UPDATE_TEXT_FADE_TIME;
			if( Title_TextFade > 1.0F )
				Title_TextFade = 1.0F;
		}
	}

	if( CurrentMenu == &MENU_NEW_Update )
	{
		/* MenuChange picks the first item with a callback, which is the
		 * primary action even when that action is disabled. Keep the cursor on
		 * a live action; when a state has none (installing, pre-download),
		 * park it on the menu's terminator so no empty line is highlighted
		 * and A does nothing. */
		MENUITEM * wanted = nullptr;
		if( CurrentMenuItem == & MENU_NEW_Update.Item[2] && primary )
			wanted = CurrentMenuItem;
		else if( CurrentMenuItem == & MENU_NEW_Update.Item[3] && secondary )
			wanted = CurrentMenuItem;
		else if( primary )
			wanted = & MENU_NEW_Update.Item[2];
		else if( secondary )
			wanted = & MENU_NEW_Update.Item[3];
		else
			wanted = & MENU_NEW_Update.Item[5];
		CurrentMenuItem = wanted;
		NoMenuBack = busy;
	}
}

static void UpdateMenuEntry( MENU * /*Menu*/ )
{
	/* The text fades up once the green panel has slid into place, so it
	 * starts dark and comes up with the VDU. */
	Title_TextFade = 0.0F;
	UpdateMenuRefresh();
	NoMenuBack = update_busy();
}

static void UpdatePrimaryAction( MENUITEM * /*Item*/ )
{
	switch( update_state() )
	{
	case UpdateState::UpdateAvailable:
		update_start_install();
		break;

	case UpdateState::Failed:
	case UpdateState::Cancelled:
		update_retry_check();
		break;

	case UpdateState::ReadyToRelaunch:
		if( update_relaunch() )
		{
			LastMenu = CurrentMenu;
			VduClear();
			MyGameStatus = STATUS_QuittingFromTitles;
		}
		break;

	default:
		break;
	}

	UpdateMenuRefresh();
	NoMenuBack = update_busy();
}

static void UpdateSecondaryAction( MENUITEM * /*Item*/ )
{
	switch( update_state() )
	{
	case UpdateState::Downloading:
		update_cancel();
		break;

	case UpdateState::ReadyToRelaunch:
	case UpdateState::Installing:
		break;

	default:
		update_dismiss();
		MenuBack();
		break;
	}

	UpdateMenuRefresh();
}

#ifdef __3DS__
/* The offer never opens the update menu by itself: a line at the bottom of
 * the top screen says an update is waiting and to press Y, and Y opens the
 * menu. The line is the affordance, so the menu only opens where the line
 * is shown: on the start menu, with an offer the player has not dismissed. */
static bool UpdateStartMenuIs( void )
{
	/* MENU_Start is a copy that QuickStart can replace with the create-game
	 * or connection menus (title.cpp's QuickStart block), so the pointer
	 * alone does not say "the start menu": the entry function does. */
	return CurrentMenu == &MENU_Start && CurrentMenu->FuncEntry == InitStartMenu;
}

static void UpdateOfferKeyCheck( void )
{
	/* DisplayTitle also runs for the waiting-to-start, starting-multiplayer
	 * and between-levels statuses, and the Y edge is a raw button: everything
	 * that is not the title screen's own menu must ignore it. */
	if( MyGameStatus != STATUS_Title || ! UpdateStartMenuIs() )
		return;
	if( WasteAFrame || QuickStart != QuickStartMode::None )
		return;
	if( controls_3ds_menu_is_open() || platform_text_editor_is_open() )
		return;
	if( MenuState == MENUSTATE_Text || MenuState == MENUSTATE_Text2 )
		return;
	if( MenuStackLevel >= MAXMENULEVELS )
		return;
	if( ! update_offer_pending() )
		return;
	if( ! platform_update_key_pressed() )
		return;

	/* The camera pans to the VDU the menu lives on; without starting this
	 * timer the VDU never becomes ready and the menu would open blank. */
	if( ( CameraStatus != CAMERA_AtLeftVDU ) && ( CameraStatus != CAMERA_AtRightVDU ) )
		MENU_NEW_Update.MenuStatus = TITLE_TIMER_NormalPanToRightVDU;
	else
		MENU_NEW_Update.MenuStatus = CurrentMenu->MenuStatus;

	MenuChangeEx( &MENU_NEW_Update );
}

/* ---- the updater's line at the bottom of the top screen ---------------- */

/* The offer line, in the in-game HUD's 4x5 font (the same one the yellow
 * HUD messages use) along the bottom of the top screen. The offer scrolls:
 * it is an invitation, and the motion is what makes a line at the edge of
 * the screen read as something to look at. The checking line sits still and
 * centred, because a moving line is harder to read. */
constexpr float UPDATE_LINE_SCROLL_PX_PER_TICK = 1.0F;	/* ~71 px/s at 71 Hz */
constexpr int UPDATE_LINE_GAP = 40;						/* blank px between passes */

static void UpdateOfferLine( void )
{
	static float scroll = 0.0F;
	static char last_line[ 96 ] = "";
	char line[ 96 ];
	const int screen_w = render_info.window_size.cx;
	const int screen_h = render_info.window_size.cy;
	bool scrolls = false;

	line[0] = 0;

	if( MyGameStatus == STATUS_Title && update_state() == UpdateState::Checking )
	{
		/* What the game is doing, not an invitation: it sits still and
		 * centred, because it is only on screen for a moment and a line
		 * that moves is harder to read. */
		snprintf( line, sizeof( line ), "checking for updates..." );
	}
	else if( MyGameStatus == STATUS_Title && CurrentMenu != &MENU_NEW_Update &&
		update_offer_pending() && UpdateStartMenuIs() )
	{
		/* The invitation scrolls: it is the one line that has to catch the
		 * player's eye at the edge of the screen. */
		snprintf( line, sizeof( line ), "update available - press Y to update" );
		scrolls = true;
	}

	if( line[0] == 0 )
	{
		scroll = 0.0F;
		last_line[0] = 0;
		return;
	}

	const int text_w = (int) strlen( line ) * FontWidth;
	const int period = screen_w + text_w + UPDATE_LINE_GAP;

	/* A new line starts its pass from the right edge. */
	if( strcmp( line, last_line ) != 0 )
	{
		copy_string( last_line, sizeof( last_line ), line );
		scroll = 0.0F;
	}

	int x;

	if( scrolls )
	{
		scroll += UPDATE_LINE_SCROLL_PX_PER_TICK * framelag;
		if( scroll >= (float) period )
		{
			/* One frame is a small step, but a stall (a load, a suspend) can
			 * be longer than the whole pass: start it again rather than
			 * leave the line off screen for seconds. */
			scroll = 0.0F;
		}
		/* Print4x5Text treats x == -1 as "carry on from the last pen
		 * position", so the drawn x must never be exactly -1. */
		x = screen_w - (int) scroll;
		if( x == -1 )
			x = 0;
	}
	else
		x = ( screen_w - text_w ) / 2;

	/* The HUD's own colour (yellow by default): the line is the HUD's
	 * voice, and it follows the player's HUD colour setting. */
	Print4x5Text( line, x, screen_h - FontHeight - 4, MsgColours.HUDColour );
}
#endif

/*===================================================================
	Procedure	:		Title Display...

	Input		:		nothing...
	Output		:		bool true/false
===================================================================*/
bool DisplayTitle(void)
{
	u_int16_t i;
	MENUITEM *Item;
	LIST *l;

	if (!InitialTexturesSet && CameraStatus != CAMERA_AtStart)
	{
		InitialTexturesSet = true;

		for (i=0; i<6; i++)
		{
			Mxloadheader[i] = &ModelHeaders[BackgroundModel[i]];
			PolyAnim[i] = Mxloadheader[i]->Group[0].polyanim[0];
			PolyAnim[i]->newframe = CurrentTextures[i];
			PolyAnim[i]->State = TEXTUREANIM_Stop;
		}

		if ((CurrentDiscHighlight >= 0) && (CurrentDiscHighlight < TITLE_DISCS))
			HighlightDisc(CurrentDiscHighlight);

	}

	Translucents.clear();

	if( TitleOnceOnly )
	{

		InitShipActionList();

		InitLevels( SINGLEPLAYER_LEVELS );
		InitLevels( MULTIPLAYER_LEVELS );

		TitleOnceOnly = false;
		WhoIAm = (u_int8_t) UNASSIGNED_SHIP;

		InitScreenFonts();

#ifdef __3DS__
		/* One check per boot; the worker owns its own SOC buffer. */
		update_init_and_check();
#endif

		if ( CurrentMenu == &MENU_NEW_Error )
		{
			CameraStatus = CAMERA_AtLeftVDU;
			StackMode = DISC_MODE_NONE;
			StackStatus = DISC_NOTHING;
		}
	}

	if (!TitleInitDone && (( MyGameStatus == STATUS_Title ) || ( MyGameStatus == STATUS_BetweenLevels )))
	{
		music_play_title();

		DarkenRoomForStart( nullptr );
		TitleInitDone = true;
		NoTeamSelect = false;
		SetFOV( START_FOV );	// in case player was using nitro when finishing level!

		MENU_Start = MENU_NEW_Start;

		switch ( QuickStart )
		{
		case QuickStartMode::Start:

			InitStartMenu( nullptr );
			CameraStatus = CAMERA_AtLeftVDU;
			StackMode = DISC_MODE_NONE;
			StackStatus = DISC_NOTHING;

			MENU_Start = MENU_NEW_CreateGame;

			MenuRestart( &MENU_Start );
			StackMode = DISC_MODE_NONE;
			StackStatus = DISC_NOTHING;

			SelectConnectionToStart( nullptr );

			break;
		case QuickStartMode::Join:
			InitStartMenu( nullptr );
			CameraStatus = CAMERA_AtLeftVDU;
			StackMode = DISC_MODE_NONE;
			StackStatus = DISC_NOTHING;

			MENU_Start = MENU_NEW_ChooseConnectionToJoin;

			MenuRestart( &MENU_Start );
			StackMode = DISC_MODE_NONE;
			StackStatus = DISC_NOTHING;

			if(NetCfg.IpOnCLI)
				SelectConnectionToJoin( nullptr );
			break;

		case QuickStartMode::Notify:
			InitStartMenu( nullptr );
			CameraStatus = CAMERA_AtLeftVDU;
			StackMode = DISC_MODE_NONE;
			StackStatus = DISC_NOTHING;

			MENU_Start = MENU_NEW_Notify;

			MenuRestart( &MENU_Start );
			StackMode = DISC_MODE_NONE;
			StackStatus = DISC_NOTHING;
			break;
		default:
			if ( MyGameStatus != STATUS_BetweenLevels )
				MenuRestart( &MENU_Start );
		}
	}


#ifdef __3DS__
	update_poll();
	UpdateOfferKeyCheck();
	if( CurrentMenu == &MENU_NEW_Update )
		UpdateMenuRefresh();
	/* Queued before the scene begins, so the line is drawn in this frame's
	 * top-screen pass. */
	UpdateOfferLine();
#endif

	// initialise sfx
	for( i = 0 ; i < MAX_SFX ; i++ )
		LastDistance[i] = 100000.0F;

#ifdef __3DS__
	/* [3DS] What the top screen shows this frame, decided before the scene opens:
	 * FSBeginScene reads the stereo state this produces (it gates the stereo
	 * vertex memo on it) and binds the top-screen target this may have just
	 * swapped. The front-end is ALWAYS Classic whatever the player picked for the
	 * game — the crate and the holos sit far nearer than a bike ever gets, so
	 * Deep's zero plane, twice as far away, would push them much further out in
	 * front of the screen (issue #6). The depth is still the player's: it is a
	 * comfort setting about how much stereo there is at all, and someone who runs
	 * with depth 2 to avoid eye strain should not get the full effect on a menu
	 * they cannot opt out of. Depth 0, or the 3D slider down, means one mono pass;
	 * and with 800px Mode on and the slider down, this is where the front-end
	 * switches to the wide panel (issue #8). */
	platform_update_top_screen( true /* force classic front-end */ );
#endif

	if (!FSBeginScene())
	{
		Msg( "DisplayTitle() : BeginScene failed\n" );
		return false;
	}

	//Set up camera
	MakeViewMatrix(&View, &Look, &Up, &CurrentCamera.Mat);
	MatrixTranspose( &CurrentCamera.Mat, &CurrentCamera.InvMat );
	CurrentCamera.Pos = View;
	CurrentCamera.GroupImIn = -1;
	CurrentCamera.Viewport = viewport;
	CurrentCamera.Viewport.X = 0;
	CurrentCamera.Viewport.Y = 0;
	CurrentCamera.Viewport.Width = render_info.window_size.cx;
	CurrentCamera.Viewport.Height = render_info.window_size.cy;
	CurrentCamera.Viewport.ScaleX = CurrentCamera.Viewport.Width / (float)2.0;
	CurrentCamera.Viewport.ScaleY = CurrentCamera.Viewport.Height / (float)2.0;

	/* [3DS] The stereo state and the 800px wide mode were settled above, before
	 * FSBeginScene, by platform_update_top_screen — see the note there. */
	if( render_info.stereo_enabled )
	{
		if(!RenderCurrentCameraInStereo(RenderCurrentMenu))
			return false;
	}
	else
	{
		if(!RenderCurrentMenu())
			return false;
	}

#ifdef __3DS__
	if ( platform_text_editor_bottom_wanted() )
		DrawTitleTextEditor();
#endif

	if (!FSEndScene())
	{
		Msg( "DisplayTitle() : EndScene failed\n" );
		return false;
	}

	ScreenPolyProcess();

	PulsateVDU();
	RotateHoloLight();

	switch (StackMode)
	{
	case DISC_MODE_ALL:
		RotateAllDiscs();
		break;
	case DISC_MODE_ONE:
		RotateOneDisc(TITLE_MODEL_Disc3);
		break;
	}

	/****************************************/
	ProcessHoloModel();
	GetTitleMessage();
	/*******************
	Event handling
	*******************/
	ProcessTimers();
	ProcessEvents();

	MorphHoloLight();

	ProcessTextItems();

	if( CurrentMenu && CurrentMenuItem )
	{
		MenuDraw( CurrentMenu );

		if (!WasteAFrame)
		{
			MenuItemDrawCursor( CurrentMenuItem );

			MenuProcess();
		}else
		{	NewMenuSelectMode(nullptr);
			WasteAFrame = false;
		}
	}
	else
	{
		if( MyGameStatus == STATUS_Title )
			MenuRestart( &MENU_Start );
		SetFOV(START_FOV);
	}

	if (CurrentMenu)
	{
		for( Item = CurrentMenu->Item ; Item->x >= 0 ; Item++ )
		{
			if ( (Item->FuncDraw == DrawFlatMenuList) || (Item->FuncDraw == DrawSplitMenuList) )
			{
				l = (LIST *)(Item->Variable);

				if ( l->FuncInfo )
					l->FuncInfo( l );

				AddToFlatMenuList( Item );
			}
		}
	}

	return true;
}

static int SelectionColour( void )
{
	static int colour_table[ 16 ] =
	{
		0, 1, 2, 3, 4, 5, 6, 7, 7, 6, 5, 4, 3, 2, 1, 0
	};
	return colour_table[ ( SDL_GetTicks() / ( 14 * 4 ) ) & 15 ];
}

/*===================================================================
	Procedure	:		Menu restart...
	Input		:		MENU * ...
	Output		:		Nothing
===================================================================*/
void MenuRestart( MENU * Menu )
{
	/* [3DS] Previously blocked during STATUS_SinglePlayer due to stale
	 * SDLK_ESCAPE events from level loading.  Fixed by three-step guard
	 * in oct2.cpp: hidScanInput + input_buffer_reset + MenuAbort in
	 * STATUS_PostStartingSinglePlayer, plus one-shot guard on first
	 * STATUS_SinglePlayer frame. */
	if ( MyGameStatus == STATUS_SinglePlayer )
	{
		PauseAllSfx();
	}

	FramesIgnored = 0;

	input_buffer_reset();

	if ( QuickStart == QuickStartMode::None )
	{
		if ((CameraStatus == CAMERA_AtDiscs) || (CameraStatus == CAMERA_AtLeftVDU) || (CameraStatus == CAMERA_AtRightVDU))
		{
			StackMode = DISC_MODE_ALL;
			StackStatus = DISC_EXPAND;
			DoHighlight = true;
		}
	}

	if (((CameraStatus == CAMERA_AtLeftVDU) || (CameraStatus == CAMERA_AtRightVDU)) && LastMenu )
	{
		VduClear();
	}

	MenuStackLevel = 0;
	LastMenu = CurrentMenu;
	CurrentMenu = Menu;
	CurrentMenuItem = CurrentMenu->Item;

	// find first item with select callback and callit
	while ( !CurrentMenuItem->FuncSelect && (CurrentMenuItem->x >= 0 ) )
	{
		CurrentMenuItem++;
	}

	// fire menu entry function
	if ( CurrentMenu->FuncEntry )
	{
		CurrentMenu->FuncEntry( CurrentMenu );
	}

	// go into selection mode by default
	MenuState = MENUSTATE_Select;

	// fire selection event on item if it exists
	// this must come last so it can change things like MenuState
	MenuItemSelect(CurrentMenuItem);
}


/*===================================================================
	Procedure	:		Menu exit (backing out nicely)...
	Input		:		Nothing
	Output		:		Nothing
===================================================================*/
void MenuExit( void )
{
	while ( MenuStackLevel >= 0 && CurrentMenu )
	{
		MenuBack();
	}
	MenuState = MENUSTATE_Select;
}

/*===================================================================
	Procedure	:		Menu abort (immediately)...
	Input		:		Nothing
	Output		:		Nothing
===================================================================*/
void MenuAbort( void )
{
	if ( (CameraStatus == CAMERA_AtLeftVDU || CameraStatus == CAMERA_AtRightVDU) && CurrentMenu )
	{
		LastMenu = CurrentMenu;
		VduClear();
	}

	CurrentMenu = nullptr;
	CurrentMenuItem = nullptr;
	MenuStackLevel = 0;
	MenuState = MENUSTATE_Select;
	OldMenuStatus = 0;
}

/*===================================================================
	Procedure	:		Draw the Name in a menu item...
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void	MenuItemDrawName( MENUITEM * Item )
{
	int	x;
	int	y;

	if ( Item->StrPnt )
	{
		x = (int) ( ( Item->x >> 1 ) * ModeScaleX );
		y = (int) ( ( Item->y >> 1 ) * ModeScaleY );

		Print4x5Text( (char*)Item->StrPnt , x , y , InGameMenuColour );
	}
}


/*===================================================================
	Procedure	:		Draw the Name in a paged menu item...
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void	MenuItemDrawPageName( MENUITEM * Item )
{
	int	x;
	int	y;;
	int page;

	page = (int)(intptr_t) Item->Value;
	if ( Item->StrPnt && page == CurrentPage )
	{
		x = (int) ( ( Item->x >> 1 ) * ModeScaleX );
		y = (int) ( ( Item->y >> 1 ) * ModeScaleY );

		Print4x5Text( (char*)Item->StrPnt , x , y , InGameMenuColour );
	}
}

void DrawKeyDefPage( MENUITEM * Item )
{
	static char page[ 80 ];
	int	x;
	int	y;
	static int col = 0;

	snprintf( page, sizeof( page ), LT_PageNo, CurrentPage + 1, MaxPage );
	x = (int) ( ( Item->x >> 1 ) * ModeScaleX );
	y = (int) ( ( Item->y >> 1 ) * ModeScaleY );
	if ( MaxPage > 1 )
	{
		if ( !CurrentPage )
			append_string( page, sizeof( page ), LT_PageDown );
		else if ( CurrentPage < MaxPage - 1 )
			append_string( page, sizeof( page ), LT_PageUpDown );
		else
			append_string( page, sizeof( page ), LT_PageUp );
	}
	Print4x5Text( page, x, y, col );
}

void DrawKeyDefHelp1( MENUITEM * Item )
{
	static char help[ 80 ];
	int	y;
	static int col = 0;
	char *keyname;

	if ( CurrentMenuItem && CurrentMenuItem->FuncSelect == SelectKeyDef )
	{
		keyname = (char *) CurrentMenuItem->StrPnt;
		if ( MenuState == MENUSTATE_Keydef )
		{
			snprintf( help, sizeof( help ), LT_PressKey/*"press key or button for %s"*/, keyname );
		}
		else
		{
			DEFKEY *kdef;

			kdef = (DEFKEY *) CurrentMenuItem->Variable;
			if ( kdef->def->keys > 1 )
			{
				if ( kdef->selected_key < 1 )
					snprintf( help, sizeof( help ), LT_ViewAlternateKeys, keyname );
				else if ( kdef->selected_key < kdef->def->keys - 1 )
					snprintf( help, sizeof( help ), LT_ViewAlternateKeys/*"[left/right]=view alternate keys for %s"*/, keyname );
				else
					snprintf( help, sizeof( help ), LT_ViewAlternateKeys2, keyname );
			}
			else
			{
				help[ 0 ] = 0;
			}
		}
	}
	else
	{
		snprintf( help, sizeof( help ), LT_SelectControl/*"[up/down]=select control"*/ );
	}
	y = (int) ( ( Item->y >> 1 ) * ModeScaleY );
	CenterPrint4x5Text( help, y, col );
}

void DrawKeyDefHelp2( MENUITEM * Item )
{
	static char help[ 80 ];
	int	y;
	static int col = 0;
	char *keyname;

	if ( CurrentMenuItem && CurrentMenuItem->FuncSelect == SelectKeyDef )
	{
		keyname = (char *) CurrentMenuItem->StrPnt;
		if ( MenuState == MENUSTATE_Keydef )
		{
			snprintf( help, sizeof( help ), LT_Cancel/*"[esc]=cancel"*/ );
		}
		else
		{
			snprintf( help, sizeof( help ), LT_Add/*"[enter]=add, [del]=remove key for %s"*/, keyname );
		}
	}
	else
	{
		help[ 0 ] = 0;
	}
	y = (int) ( ( Item->y >> 1 ) * ModeScaleY );
	CenterPrint4x5Text( help, y, col );
}


constexpr int HELP_MAX = 64;

#define UNCONNECTED1 LT_Unconnected1/*" is not connected"*/
#define UNCONNECTED2 LT_Unconnected2/*" unconnected"*/
#define DUPLICATE_SEP	"+"
#define ABBREVIATED	"..."

void DrawKeyDefHelp3( MENUITEM * Item )
{
	static char help[ HELP_MAX * 2 ];
	int	y;
	static int col = 0;
	char *keyname;

	help[ 0 ] = 0;
	if ( CurrentMenuItem && CurrentMenuItem->FuncSelect == SelectKeyDef )
	{
		if ( MenuState != MENUSTATE_Keydef )
		{
			DEFKEY *kdef;
			int duplicates;
			VirtualKeycode keycode;
			char *keyword;
			MENUITEM *item;
			int help_length;
			int k;
			int joystick;

			kdef = (DEFKEY *) CurrentMenuItem->Variable;
			if ( kdef->def->keys )
			{
				keycode = kdef->def->key[ kdef->selected_key ];
				if ( keycode )
				{
					if ( KEY_ON_JOYSTICK( keycode )
						&& ( ( joystick = KEY_JOYSTICK( keycode ) ) >= 0 )
						&& ( joystick < Num_Joysticks )
						&& !JoystickInfo[ joystick ].connected )
					{
						copy_string( help, HELP_MAX, JoystickInfo[ KEY_JOYSTICK( keycode ) ].Name );
						if ( strlen( help ) + strlen( UNCONNECTED1 ) < HELP_MAX )
							append_string( help, sizeof( help ), UNCONNECTED1 );
						else if ( strlen( help ) + strlen( UNCONNECTED2 ) < HELP_MAX )
							append_string( help, sizeof( help ), UNCONNECTED2 );
					}
					else
					{
						keyword = (char *) key_name( keycode );
						if ( keyword )
						{
							duplicates = 0;
							snprintf( help, sizeof( help ), LT_AlsoControls/*"[%s] also controls "*/, keyword );
							for ( item = &MENU_Keyboard.Item[ 0 ]; item->x >= 0; item++ )
							{
								if ( item->FuncDraw == DrawKeyDef && item != CurrentMenuItem )
								{
									kdef = (DEFKEY *) item->Variable;
									for ( k = 0; k < kdef->def->keys; k++ )
									{
										if ( kdef->def->key[ k ] == keycode )
										{
											keyname = (char *) item->StrPnt;
											help_length = strlen( help ) + strlen( keyname );
											if ( duplicates )
												help_length += strlen( DUPLICATE_SEP );
											if ( help_length < HELP_MAX )
											{
												if ( duplicates++ )
													append_string( help, sizeof( help ), DUPLICATE_SEP );
												append_string( help, sizeof( help ), keyname );
											}
											else
											{
												help_length = strlen( help );
												if ( help_length + 1 < HELP_MAX  )
													strncat( help, "+" ABBREVIATED, HELP_MAX - 1 - help_length );
												else
													copy_string( help + HELP_MAX - 4, 4, ABBREVIATED );
												help[ HELP_MAX - 1 ] = 0;
											}
											break;
										}
									}
								}
							}
							if ( !duplicates )
								help[ 0 ] = 0;
						}
					}
				}
			}
		}
	}
	if ( help[ 0 ] )
	{
		y = (int) ( ( Item->y >> 1 ) * ModeScaleY );
		CenterPrint4x5Text( help, y, col );
	}
}

/*===================================================================
	Procedure	:		Draw the Name and string variable in a menu item...
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void DrawNameVar( MENUITEM * Item )
{
	int	x;
	int	y;
	char *var;

	x = (int) ( ( Item->x >> 1 ) * ModeScaleX );
	y = (int) ( ( Item->y >> 1 ) * ModeScaleY );

	Print4x5Text( (char*)Item->StrPnt , x , y , InGameMenuColour );
	var = (char *)(Item->Variable);
	Print4x5Text( var, -1 , y , 1 );

}

/*===================================================================
	Procedure	:		Draw the help key and description in a menu item...
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void	DrawHelpKey( MENUITEM * Item )
{
	int	x;
	int	y;
	char *key;

	x = (int) ( ( Item->x >> 1 ) * ModeScaleX );
	y = (int) ( ( Item->y >> 1 ) * ModeScaleY );

	key = (char *)(Item->Value);
	if ( key )
		Print4x5Text( key, x , y , 1 );
	x = (int) ( ( ( Item->x + 64 ) >> 1 ) * ModeScaleX );
	Print4x5Text( (char*)Item->StrPnt , x, y , InGameMenuColour );
}

/*===================================================================
	Procedure	:		Menu Draw..draws the title and all other text..
	Input		:		MENU * Menu...
	Output		:		Nothing
===================================================================*/
void MenuDraw( MENU * Menu )
{
	MENUITEM * Item;
	int	y;

	y = (int) ( ( 80 >> 1 ) * ModeScaleY );

	if ( Menu->MenuFuncDraw )
		Menu->MenuFuncDraw ( &DiscStatus);

	if (CameraStatus == CAMERA_AtStart)
		CenterPrint4x5Text( (char*)Menu->Name , y , InGameMenuColour );

	// only use menu item draw functions if not at VDU
	if ((CameraStatus != CAMERA_AtLeftVDU) && (CameraStatus != CAMERA_AtRightVDU))
	{
		for( Item = Menu->Item ; Item->x >= 0 ; Item++ )
		{
			if( Item->FuncDraw )

			{
				Item->FuncDraw( Item );
			}
		}
	}


}


void MenuChangeEx( MENU *Menu )
{
	MENUITEM Item;

	memset( &Item, 0, sizeof( MENUITEM ) );
	Item.Value = ( void *)Menu;
	MenuChange( &Item );
}

/*===================================================================
	Procedure	:		Menu Change...
	Input		:		MENUI
	TEM * ITEM...
	Output		:		Nothing
===================================================================*/
void MenuChange( MENUITEM * Item )
{

	MenuState = MENUSTATE_Select;

	DoHighlight = true;	//menu has changed, therefore ensure option is highlighted


	PanDone = false;

	OldMenuStatus = CurrentMenu->MenuStatus;

	if ( MenuStackLevel < MAXMENULEVELS )
	{
		MenuStack[ MenuStackLevel ] = CurrentMenu;
		MenuItemStack[ MenuStackLevel ] = CurrentMenuItem;
		LastMenu = CurrentMenu;
		MenuStackLevel++;
		CurrentMenu = (MENU*) Item->Value;


		// Animate discs if neccesary
		if ((CurrentMenu->MenuStatus == TITLE_TIMER_ChooseDiscPan) && (OldMenuStatus == TITLE_TIMER_ChooseDiscPan))

		{	StackMode = DISC_MODE_ALL;
			StackStatus = DISC_EXPAND;
		}


		CurrentMenuItem = CurrentMenu->Item;
		while ( !CurrentMenuItem->FuncSelect && (CurrentMenuItem->x >= 0 ) )
		{
			CurrentMenuItem++;
		}
		NoMenuBack = false;
		if ( CurrentMenu->FuncEntry && !IgnoreMenuFuncs)
		{
			CurrentMenu->FuncEntry( CurrentMenu );
		}

		// Process VDU if neccessary
		if ( ((CameraStatus == CAMERA_AtLeftVDU) || (CameraStatus == CAMERA_AtRightVDU)) && VDU_Ready)
		{
			VduClear();
			ProcessVduItems(CurrentMenu);
			LastMenuItem = nullptr;
		}
	}

}

/*===================================================================
	Procedure	:		Menu Change back a level...
	Input		:		Nothing
	Output		:		Nothing
===================================================================*/
void MenuBack()
{
	if ( MyGameStatus == STATUS_BetweenLevels )
		return;

#ifdef __3DS__
	/* B cancels a running download, and that press belongs to the updater
	 * alone: it must not also back out of the menu. The library refuses a
	 * cancel once the install has started (the title is being overwritten),
	 * so this can never stop an install mid-write. */
	if ( CurrentMenu == &MENU_NEW_Update && update_state() == UpdateState::Downloading )
	{
		update_cancel();
		return;
	}
#endif

	/* Backing out of the update menu closes it; the offer stays, so the line
	 * at the bottom of the top screen is still there and Y opens the menu
	 * again. "Not now" is the explicit way to dismiss the offer. */
	if ( CurrentMenu == &MENU_NEW_Update && ! update_busy() &&
		update_state() != UpdateState::UpdateAvailable )
		update_dismiss();

	if ( NoMenuBack )
		return;

	if ( MenuStackLevel )
	{
		if ( !InTitleRoom )
			PlayCursorSfx();

		DoHighlight = true;	//menu has changed, therefore ensure option is highlighted


		PanDone = false;

		OldMenuStatus = CurrentMenu->MenuStatus;

		// if going back to old menu system...
		if ( CurrentMenu == &MENU_NEW_Start )
		{
			CameraStatus = CAMERA_AtStart;
		}


		if ( CurrentMenu->FuncExit && !IgnoreMenuFuncs)
		{
			CurrentMenu->FuncExit( CurrentMenu );
			if (!CurrentMenu)
				return;
		}

		MenuStackLevel--;
		if ( MenuStackLevel < 0 )
		{
			MenuStackLevel = 0;
			return;
		}
		LastMenu = CurrentMenu;
		CurrentMenu = MenuStack[ MenuStackLevel ];
		CurrentMenuItem = MenuItemStack[ MenuStackLevel ];

		if (CameraStatus == CAMERA_AtDiscs)
			SetTextures(CurrentMenu);

		// Animate discs if neccesary
		if ((OldMenuStatus == TITLE_TIMER_ChooseDiscPan) && (CurrentMenu->MenuStatus == TITLE_TIMER_ChooseDiscPan))
		{	StackMode = DISC_MODE_ALL;
			StackStatus = DISC_EXPAND;
		}

		// Process VDU if neccessary
		if ((CameraStatus == CAMERA_AtLeftVDU) || (CameraStatus == CAMERA_AtRightVDU))
		{
			VduClear();
			ProcessVduItems(CurrentMenu);
			LastMenuItem = nullptr;
		}

	}
	else if ( CurrentMenu )
	{
		if ( CurrentMenu->FuncExit && !IgnoreMenuFuncs)
		{
			CurrentMenu->FuncExit( CurrentMenu );
		}

		LastMenu = CurrentMenu;
		VduClear();

		CurrentMenu = nullptr;
		CurrentMenuItem = nullptr;

		if ( ( MyGameStatus == STATUS_Title ) && ( QuickStart != QuickStartMode::None ) )
		{
			TitleReset( nullptr );
		}

		if ( MyGameStatus == STATUS_SinglePlayer )
		{
			ReTriggerSfx();
		}

		// ensure cheat message is not displayed next time in menus
		FlashTextActive = 0.0F;
	}
}

/*===================================================================
	Procedure	:		Menu item for Change back a level...
	Input		:		Nothing
	Output		:		Nothing
===================================================================*/
void MenuItemBack( MENUITEM * /*item*/ )
{
	MenuBack();
}


/*===================================================================
	Procedure	:		Draw the Name in a menu item...
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void	MenuItemDrawCursor( MENUITEM * Item )
{
	int	x;
	int	y;

	switch (CameraStatus)
	{
	case CAMERA_AtDiscs:
		/* A menu item's y is the disc index only for the disc menus. The flat
		 * VDU menus (the update menu, the error message) use y as a screen
		 * coordinate, and taking it for a disc index both corrupts the disc
		 * highlight and indexes PolyAnim[] out of range. */
		if (Item->y < 0 || Item->y >= TITLE_DISCS)
			break;

		if (((CurrentDiscHighlight != Item->y) || DoHighlight) && (StackStatus == DISC_NOTHING))
		{	if (CurrentDiscHighlight != -1)
				ResetDisc(CurrentDiscHighlight);
			CurrentDiscHighlight = Item->y;
			HighlightDisc(CurrentDiscHighlight);
			DoHighlight = false;
		}
		break;
	case CAMERA_AtStart:
		if ( MenuState != MENUSTATE_Select && MenuState != MENUSTATE_SelectKeydef )
			return;
		x = (int) ( ( ( Item->x - 18 ) >> 1 ) * ModeScaleX );
		y = (int) ( ( Item->y >> 1 ) * ModeScaleY );

		if ( !( Item->highlightflags & TEXTFLAG_AutoSelect ) )
			Print4x5Text( "0" , x , y , 0 );
		break;
	}


}

/*===================================================================
	Procedure	:		Cursor Movement Functions...
	Input		:		Nothing
	Output		:		Nothing
===================================================================*/
void PlayCursorSfx( void )
{
	if ( InTitleRoom )
	{
		if ( CameraStatus == CAMERA_AtDiscs )
			PlaySfx( SFX_MoveStackOption, 1.0F );
		else
			PlaySfx( SFX_VidText, 1.0F );
	}else
	PlaySfx( SFX_VidText, 1.0F );
}

bool ItemSelectable( MENUITEM *item )
{
	if (item->highlightflags & TEXTFLAG_Unselectable)
		return false;

	if ( NoTeamSelect && ( item->highlightflags & TEXTFLAG_TeamItem ) )
		return false;

	return true;
}

void CursorUp()
{
	int x;
	int y;
	MENUITEM *next;
	MENUITEM *wrap;
	MENUITEM *item;



	x = CurrentMenuItem->x;
	y = CurrentMenuItem->y;

	next = nullptr;
	wrap = nullptr;
	for ( item = CurrentMenu->Item; item->x >= 0; item++ )
	{
		if ( item->FuncSelect && ItemSelectable( item ) )
		{
			if ( ( item != CurrentMenuItem ) &&	( item->y < y ) &&
				( !next || ( ( abs( item->y - y ) + ( abs( item->x - x ) ) <= ( abs( next->y - y ) + abs( next->x - x ) ) ) ) ) )
			{
				next = item;
			}
			if ( !wrap || ( ( item->y >= wrap->y ) && ( abs( item->x - x ) <= abs( wrap->x - x ) ) ) )
			{
				wrap = item;
			}
		}
	}
	if ( next )
	{
		CurrentMenuItem = next;
		PlayCursorSfx();
	}
	else
	{
		if ( wrap )
		{
			CurrentMenuItem = wrap;
			PlayCursorSfx();

		}
	}
}

void CursorDown()
{
	int x;
	int y;
	MENUITEM *next;
	MENUITEM *wrap;
	MENUITEM *item;



	x = CurrentMenuItem->x;
	y = CurrentMenuItem->y;
	next = nullptr;
	wrap = nullptr;
	for ( item = CurrentMenu->Item; item->x >= 0; item++ )
	{
		if ( item->FuncSelect && ItemSelectable( item ) )
		{
			if ( ( item != CurrentMenuItem ) &&	( item->y > y ) &&
				( !next || ( ( abs( item->y - y ) + ( abs( item->x - x ) ) <= ( abs( next->y - y ) + abs( next->x - x ) ) ) ) ) )
			{
				next = item;
			}
			if ( !wrap || ( ( item->y <= wrap->y ) && ( abs( item->x - x ) <= abs( wrap->x - x ) ) ) )
			{
				wrap = item;
			}
		}
	}
	if ( next )
	{
		CurrentMenuItem = next;
		PlayCursorSfx();

	}
	else
	{
		if ( wrap )
		{
			CurrentMenuItem = wrap;
			PlayCursorSfx();
		}
	}

}


void CursorLeft()
{
	int x;
	int y;
	MENUITEM *next;
	MENUITEM *wrap;
	MENUITEM *item;



	x = CurrentMenuItem->x;
	y = CurrentMenuItem->y;
	next = nullptr;
	wrap = nullptr;
	for ( item = CurrentMenu->Item; item->x >= 0; item++ )
	{
		if ( item->FuncSelect && ItemSelectable( item ) )
		{
			if ( ( item != CurrentMenuItem ) &&	( item->x < x ) &&
				( !next || ( ( abs( item->y - y ) + ( abs( item->x - x ) ) <= ( abs( next->y - y ) + abs( next->x - x ) ) ) ) ) )
			{
				next = item;
			}
			if ( !wrap || ( ( item->x >= wrap->x ) && ( abs( item->y - y ) <= abs( wrap->y - y ) ) ) )
			{
				wrap = item;
			}
		}
	}
	if ( next )
	{
		CurrentMenuItem = next;
		PlayCursorSfx();

	}
	else
	{
		if ( wrap )
		{
			CurrentMenuItem = wrap;
		}
	}
}

void CursorRight()
{
	int x;
	int y;
	MENUITEM *next;
	MENUITEM *wrap;
	MENUITEM *item;



	x = CurrentMenuItem->x;
	y = CurrentMenuItem->y;
	next = nullptr;
	wrap = nullptr;
	for ( item = CurrentMenu->Item; item->x >= 0; item++ )
	{
		if ( item->FuncSelect && ItemSelectable( item ) )
		{
			if ( ( item != CurrentMenuItem ) &&	( item->x > x ) &&
				( !next || ( ( abs( item->y - y ) + ( abs( item->x - x ) ) <= ( abs( next->y - y ) + abs( next->x - x ) ) ) ) ) )
			{
				next = item;
			}
			if ( !wrap || ( ( item->x <= wrap->x ) && ( abs( item->y - y ) <= abs( wrap->y - y ) ) ) )
			{
				wrap = item;
			}
		}
	}
	if ( next )
	{
		CurrentMenuItem = next;
		PlayCursorSfx();

	}
	else
	{
		if ( wrap )
		{
			CurrentMenuItem = wrap;
		}
	}
}


void CursorHome()
{
	MENUITEM *next;
	MENUITEM *item;



	next = nullptr;
	for ( item = CurrentMenu->Item; item->x >= 0; item++ )
	{
		if ( item->FuncSelect && ItemSelectable( item ) )
		{
			if ( !next || ( ( item->x <= next->x ) && ( item->y <= next->y ) ) )
			{
				next = item;
			}
		}
	}
	if ( next )
	{
		CurrentMenuItem = next;
		PlayCursorSfx();
	}
}


void CursorEnd()
{
	MENUITEM *next;
	MENUITEM *item;



	next = nullptr;
	for ( item = CurrentMenu->Item; item->x >= 0; item++ )
	{
		if ( item->FuncSelect && ItemSelectable( item ) )
		{
			if ( !next || ( ( item->x >= next->x ) && ( item->y >= next->y ) ) )
			{
				next = item;
			}
		}
	}
	if ( next )
	{
		CurrentMenuItem = next;
		PlayCursorSfx();
	}
}


void CursorSearch( char *keyword )
{
	int x;
	int y;
	MENUITEM *next;
	MENUITEM *wrap;
	MENUITEM *item;
	int keyword_len;



	if ( !keyword )
		return;
	keyword_len = strlen( keyword );
	if ( !keyword_len )
		return;
	x = CurrentMenuItem->x;
	y = CurrentMenuItem->y;
	next = nullptr;
	wrap = nullptr;
	for ( item = CurrentMenu->Item; item->x >= 0; item++ )
	{
		if ( item->FuncSelect  && ItemSelectable( item ) )
		{
			if ( ( ( item->x > x ) || ( item->y > y ) )
				&& ( !next || ( ( abs( item->x - x ) + abs( item->y - y ) ) <= ( abs( next->x - x ) + abs( next->y - y ) ) ) )
				&& item->StrPnt && !strncasecmp( (char*)item->StrPnt, keyword, keyword_len ) )
			{
				next = item;
			}
			if ( ( ( item->x < x ) || ( item->y < y ) )
				&& ( !wrap || ( ( abs( item->x - x ) + abs( item->y - y ) ) >= ( abs( wrap->x - x ) + abs( wrap->y - y ) ) ) )
				&& item->StrPnt && !strncasecmp( (char*)item->StrPnt, keyword, keyword_len ) )
			{
				wrap = item;
			}
		}
	}
	if ( next )
	{
		CurrentMenuItem = next;
		PlayCursorSfx();

	}
	else if ( wrap )
	{
		CurrentMenuItem = wrap;
		PlayCursorSfx();
	}
	else
	{
		SearchKey( 0 );
	}
}


static void KeySelect( DEFKEY *kdef, int key )
{
	int k;

	if ( !key )
		return;
	for ( k = 0; k < kdef->def->keys; k++ )
	{
		if ( kdef->def->key[ k ] == key )
			kdef->selected_key = k;
	}
}


static void
KeyDeleteRepeating( DEFKEY *kdef )
{
	int j, k;

	for ( j = 0; j < kdef->def->keys; )
	{
		if ( !kdef->def->key[ j ] )
			KeyDelete( kdef, j );
		else
		{
			for ( k = j + 1; k < kdef->def->keys; )
			{
				if ( kdef->def->key[ j ] == kdef->def->key[ k ] )
					KeyDelete( kdef, k );
				else
					k++;
			}
			j++;
		}
	}

	for ( k = kdef->def->keys; k < MAX_KEYS_PER_CONTROL; k++ )
	{
		kdef->def->key[ k ] = (VirtualKeycode) 0;
	}
}

static void
KeyDelete( DEFKEY *kdef, int key )
{
	int k;

	for ( k = key; k < kdef->def->keys - 1; k++ )
	{
		kdef->def->key[ k ] = kdef->def->key[ k + 1 ];
	}
	while ( k < MAX_KEYS_PER_CONTROL )
	{
		kdef->def->key[ k++ ] = (VirtualKeycode) 0;
	}
	if ( kdef->def->keys > 0 )
		kdef->def->keys--;
	if ( kdef->def->keys > 0 )
	{
		if ( kdef->selected_key >= kdef->def->keys )
			kdef->selected_key = kdef->def->keys - 1;
	}
	else
	{
		kdef->selected_key = 0;
	}
}


static void
KeyDefine( MENUITEM *item, VirtualKeycode key )
{
	DEFKEY *kdef;

	kdef = (DEFKEY *)(item->Variable);
	if ( kdef )
	{
		if ( key )
		{
			kdef->def->key[ kdef->selected_key ] = key;
			if ( KEY_ON_JOYSTICK( key ) )
			{
				int joystick;

				joystick = KEY_JOYSTICK( key );
				if ( joystick >= 0 && joystick < Num_Joysticks && JoystickInfo[ joystick ].connected )
				{
					JoystickInfo[ joystick ].assigned = true;
				}
			};
			PlaySfx( SFX_InGameMenuSelect, 1.0F );
		}
		else
		{
			if ( !kdef->def->key[ kdef->selected_key ] )
			{
				KeyDelete( kdef, kdef->selected_key );
			}
			PlayCursorSfx();
		}
		KeyDeleteRepeating( kdef );
		KeySelect( kdef, key );
	}
}

bool ProcessDefKey( int Key )
{
	bool done;

	done = false;
	switch( Key )
	{
	case SDLK_ESCAPE:
	case SDLK_F1:
	case SDLK_F2:
	case SDLK_F3:
	case SDLK_F4:
	case SDLK_F5:
	case SDLK_F6:
	case SDLK_F7:
	case SDLK_F8:
	case SDLK_F9:
	case SDLK_F10:
	case SDLK_F11:
	case SDLK_F12:
		if ( KeyItem->Variable )
			KeyDefine( KeyItem, (VirtualKeycode) 0 );
		done = true; // back out of key definition mode if illegal key selected
		break;
	default:
		if ( Key )
		{
			if ( KeyItem->Variable )
			{
				KeyDefine( KeyItem, (VirtualKeycode) Key );
			}
			done = true;
		}
		break;
	}

	return !done;
}


void SetKeyDefPage( int page )
{
	MENUITEM *item;

	CurrentPage = page;
	MaxPage = MAX_KEYDEF_PAGES;
	for ( item = MENU_Keyboard.Item; item->x >= 0; item++ )
	{
		if ( item->FuncDraw == DrawKeyDef )
		{
			item->FuncSelect = ( (int)(intptr_t) item->Value == CurrentPage ) ? SelectKeyDef : nullptr;
		}
	}
	CurrentMenuItem = CurrentMenu->Item;
	while ( !CurrentMenuItem->FuncSelect && (CurrentMenuItem->x >= 0 ) )
	{
		CurrentMenuItem++;
	}
}

void InitKeyDefPage( MENU * /*Menu*/ )
{
	SetKeyDefPage( 0 );
	MenuState = MENUSTATE_SelectKeydef;
}


void InitKeyDef( MENU * /*Menu*/ )
{
	MenuState = MENUSTATE_SelectKeydef;
}

int ValidBikeSelected( int bike)
{
	int j;

	if ( CanSelectBike[ bike ] )
		return bike;
	for ( j = 0; j < MAXBIKETYPES; j++ )
	{
		if ( CanSelectBike[ j ] )
		{
			return j;
		}
	}
	return -1;
}


void StartTimer( int timer )
{
	if (Title_Timers[ timer ].Status == TITLE_EVENT_TIMER_IDLE)
		if (Title_Timers[ timer ].InitFunc)
			Title_Timers[ timer ].InitFunc (&Title_Timers[ timer ]);
}

void CheckMenuTimer( void )
{
	if ((CurrentMenu) && (CurrentMenu->MenuStatus))
		StartTimer( CurrentMenu->MenuStatus );
}

void SetVolumeLevels( void )
{
	VECTOR	temp;
	float dist;

	temp.x = Models[BackgroundModel[TITLE_MODEL_VDU]].Pos.x - View.x;
	temp.y = Models[BackgroundModel[TITLE_MODEL_VDU]].Pos.y - View.y;
	temp.z = Models[BackgroundModel[TITLE_MODEL_VDU]].Pos.z - View.z;

	dist = (float) sqrtf( ( temp.x * temp.x ) + ( temp.y * temp.y ) + ( temp.z * temp.z ) );
	if ( dist < 540.0F )
	{
		if ( !TitleLoopId[ TITLE_LOOP_VduAmbience ] )
		{
			TitleLoopId[ TITLE_LOOP_VduAmbience ] = PlaySfx( SFX_VDUAmbience, 0.3F );
		}
	}else
	{
		if ( TitleLoopId[ TITLE_LOOP_VduAmbience ] )
		{
			StopSfx( TitleLoopId[ TITLE_LOOP_VduAmbience ] );
			TitleLoopId[ TITLE_LOOP_VduAmbience ] = 0;
		}
	}

	if ( !TitleLoopId[ TITLE_LOOP_DiscAmbience ] )
	{
		TitleLoopId[ TITLE_LOOP_DiscAmbience ] = PlaySfx( SFX_TitleAmb, 0.3F );
	}

}

/*===================================================================
	Procedure	:		Select/operate a slider menuitem
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void SelectSlider( MENUITEM *Item )
{
	SLIDER *s;

	if (Item->highlightflags & TEXTFLAG_AutoSelect)
		MenuState = MENUSTATE_Slider2;
	else
		MenuState = MENUSTATE_Slider;

	SliderItem = Item;
	s = (SLIDER *)(Item->Variable);
	OriginalSliderValue = s->value;

}


/*===================================================================
	Procedure	:		Decrement a slider value
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void DecrementSlider( MENUITEM *Item )
{
	SLIDER *s;

	s = (SLIDER *)(Item->Variable);
	s->value -= s->step;
	if ( s->value < s->min )
		s->value = s->min;
}


/*===================================================================
	Procedure	:		Increment a slider value
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void IncrementSlider( MENUITEM *Item )
{
	SLIDER *s;

	s = (SLIDER *)(Item->Variable);
	s->value += s->step;
	if ( s->value > s->max )
		s->value = s->max;
}

/*===================================================================
	Procedure	:		Minimise a slider value
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void SliderHome( MENUITEM *Item )
{
	SLIDER *s;

	s = (SLIDER *)(Item->Variable);
	s->value = s->min;
}


/*===================================================================
	Procedure	:		Maximise a slider value
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void SliderEnd( MENUITEM *Item )
{
	SLIDER *s;

	s = (SLIDER *)(Item->Variable);
	s->value = s->max;
}


/*===================================================================
	Procedure	:		Cancel a slider selection
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void SliderSet( MENUITEM *Item )
{
	SLIDER *s;

	s = (SLIDER *)(Item->Variable);
	if ( s->FuncSet )
	{
		s->FuncSet( s );
	}
}


/*===================================================================
	Procedure	:		Cancel a slider selection
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void SliderCancel( MENUITEM *Item )
{
	SLIDER *s;

	s = (SLIDER *)(Item->Variable);
	s->value = OriginalSliderValue;
}

/*===================================================================
	Procedure	:		Draw a slider menuitem
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void DrawSlider( MENUITEM *Item )
{
	int	x;
	int	y;
	int sx;
	int ex;
	char min[20], max[20], val[20];
	SLIDER *s;

	x = (int) ( ( Item->x >> 1 ) * ModeScaleX );
	y = (int) ( ( Item->y >> 1 ) * ModeScaleY );

	// text label for the slider
	Print4x5Text( (char*)Item->StrPnt , x , y , InGameMenuColour );

	// print a space and get the start position
	sx = Print4x5Text( " ", -1, y, InGameMenuColour );

	// calculate end position
	ex = sx + (int) floorf( ( 128 >> 1 ) * ModeScaleX );

	// get the slider start/current/stop values
	s = (SLIDER *) (Item->Variable);
	snprintf( min, sizeof( min ), "%d", s->min );
	snprintf( max, sizeof( max ), "%d", s->max );
	snprintf( val, sizeof( val ), "%d", s->value );

	// slider value
	Print4x5Text( val, sx + ( ex - sx ) * ( s->value - s->min ) / ( s->max - s->min ), y, RED );

	// minimum value
	Print4x5Text( min, sx, y, GRAY );

	// max value
	Print4x5Text( max, ex, y, GRAY );
}


/*===================================================================
	Procedure	:		Select a radio button item
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void SelectRadioButton( MENUITEM *Item )
{
	if ( Item->Variable )
	{
		*((int *)(Item->Variable)) = (int)(intptr_t) Item->Value;
	}
}


/*===================================================================
	Procedure	:		Select a toggle menuitem
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void SelectToggle( MENUITEM *Item )
{

	MenuItemFunc set_toggle;

	if ( Item->Variable )
	{
		*(bool *)(Item->Variable) = !*(bool *)(Item->Variable);
		if ( Item->Value )
		{
			set_toggle = (MenuItemFunc)(Item->Value);
			set_toggle( Item );
		}
	}

}


/*===================================================================
	Procedure	:		Draw a toggle menuitem
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void DrawToggle( MENUITEM *Item )
{
	int	x;
	int	y;

	x = (int) ( ( Item->x >> 1 ) * ModeScaleX );
	y = (int) ( ( Item->y >> 1 ) * ModeScaleY );

	Print4x5Text( (char*)Item->StrPnt , x , y , InGameMenuColour );
	if ( Item->Variable )
	{
		if ( *(bool *)(Item->Variable ) )
		{
			Print4x5Text( LT_ToggleOn/*" ON"*/, -1 , y , 1 );
		}
		else
		{
			Print4x5Text( LT_ToggleOff/*" OFF"*/, -1 , y , 1 );
		}
	}
}

/*===================================================================
	Procedure	:		Draw the 3D style slider in the old in-game menu.
				DrawSlider would print the raw 0/1, which says
				nothing; the row needs the words, so it borrows
				DrawToggle's label/value layout and prints the
				style name where ON/OFF would go.
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void Draw3DStyleSlider( MENUITEM *Item )
{
	int	x;
	int	y;
	SLIDER *s;

	x = (int) ( ( Item->x >> 1 ) * ModeScaleX );
	y = (int) ( ( Item->y >> 1 ) * ModeScaleY );

	Print4x5Text( (char*)Item->StrPnt , x , y , InGameMenuColour );

	s = (SLIDER *)(Item->Variable);
	if ( s && s->value == 0 )
		Print4x5Text( " CLASSIC", -1 , y , 1 );
	else
		Print4x5Text( " DEEP", -1 , y , 1 );
}

/*===================================================================
	Procedure	:		Draw a collision perspective toggle menuitem
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void DrawColToggle( MENUITEM *Item )
{
	int	x;
	int	y;

	x = (int) ( ( Item->x >> 1 ) * ModeScaleX );
	y = (int) ( ( Item->y >> 1 ) * ModeScaleY );

	Print4x5Text( (char*)Item->StrPnt , x , y , InGameMenuColour );

	if ( ColPerspective == COLPERS_Forsaken )
		Print4x5Text( LT_ToggleShooter/*" SHOOTER"*/, -1 , y , 1 );
	else if ( ColPerspective == COLPERS_Descent )
		Print4x5Text( LT_ToggleTarget/*" TARGET"*/, -1 , y , 1 );
}

/*===================================================================
	Procedure	:		Select mature content toggle menuitem
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void SelectMatureContentToggle( MENUITEM *Item )
{
	if(*(int *) Item->Variable > 1)
		*(int *) Item->Variable = 0;
	else
		*(int *) Item->Variable =*(int *)Item->Variable + 1;
}

/*===================================================================
	Procedure	:		Draw mature content toggle menuitem
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void DrawMatureContentToggle( MENUITEM *Item )
{
	int	x;
	int	y;

	x = (int) ( ( Item->x >> 1 ) * ModeScaleX );
	y = (int) ( ( Item->y >> 1 ) * ModeScaleY );

	Print4x5Text( (char*)Item->StrPnt , x , y , InGameMenuColour );
	if ( Item->Variable )
	{
		switch(*(int*)(Item->Variable ))
		{
		case 0:
			Print4x5Text( "DISABLED", -1 , y , 1 );
			break;
		case 1:
			Print4x5Text( "TOM CRUISE", -1 , y , 1 );
			break;
		case 2:
			Print4x5Text( "GUTS", -1 , y , 1 );
			break;
		}
	}
}

/*===================================================================
	Procedure	:		Select a toggle menuitem
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void SelectColourToggle( MENUITEM *Item )
{
	if(*(int *) Item->Variable > 7)
		*(int *) Item->Variable = -1;
	else
		*(int *) Item->Variable =*(int *)Item->Variable + 1;
}

/*===================================================================
	Procedure	:		Draw message display customisation toggle menuitem
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void DrawMessagesToggle( MENUITEM *Item )
{
	int	x;
	int	y;

	x = (int) ( ( Item->x >> 1 ) * ModeScaleX );
	y = (int) ( ( Item->y >> 1 ) * ModeScaleY );

	Print4x5Text( (char*)Item->StrPnt , x , y , InGameMenuColour );
	if ( Item->Variable )
	{
		switch(*(int*)(Item->Variable ))
		{
		case -1:
			Print4x5Text( LT_DISABLED, -1 , y , 1 );
			break;
		case 0:
			Print4x5Text( LT_WHITE, -1 , y , 1 );
			break;
		case 1:
			Print4x5Text( LT_RED, -1 , y , 1 );
			break;
		case 2:
			Print4x5Text( LT_LIGHTGREEN, -1 , y , 1 );
			break;
		case 3:
			Print4x5Text( LT_BLUE, -1 , y , 1 );
			break;
		case 4:
			Print4x5Text( LT_YELLOW, -1 , y , 1 );
			break;
		case 5:
			Print4x5Text( LT_LIGHTBLUE, -1 , y , 1 );
			break;
		case 6:
			Print4x5Text( LT_PINK, -1 , y , 1 );
			break;
		case 7:
			Print4x5Text( LT_TURQUOISE, -1 , y , 1 );
			break;
		case 8:
			Print4x5Text( LT_GREY, -1 , y , 1 );
			break;
		}

	}
}


/*===================================================================
	Procedure	:		Select a key menuitem
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void SelectKey( MENUITEM *Item )
{
	MenuState = MENUSTATE_Keydef;
	KeyItem = Item;

}


/*===================================================================
	Procedure	:		Select a keydef menuitem
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void SelectKeyDef( MENUITEM *Item )
{
	MenuState = MENUSTATE_Keydef;
	KeyItem = Item;
	PlaySfx( SFX_InGameMenuSelect, 1.0F );
}

/*===================================================================
	Procedure	:		Draw a keydef menuitem
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void DrawKeyDef( MENUITEM *Item )
{
	DEFKEY *keydef;
	VirtualKeycode keycode;
	const char *keyword;
	int	x;
	int	y;
	int colour;
	static char place[ 80 ];
	int page;

	x = (int) ( ( Item->x >> 1 ) * ModeScaleX );
	y = (int) ( ( Item->y >> 1 ) * ModeScaleY );

	page = (int)(intptr_t) Item->Value;
	if ( Item->Variable && page == CurrentPage )
	{
		keydef = (DEFKEY *)(Item->Variable);
		keycode = keydef->def->key[ keydef->selected_key ];
		if ( MenuState == MENUSTATE_Keydef && Item == KeyItem )
		{
			colour = SelectionColour();
		}
		else
		{
			colour = 1;
		}
		if ( keydef->def->keys > 1 )
		{
			snprintf( place, sizeof( place ), "[%d/%d]", keydef->selected_key + 1, keydef->def->keys );
			Print4x5Text( place, x - 8 * FontWidth, y, colour );
		}
		if ( keycode )
		{
			keyword = (char *) key_name( keycode );
			if ( keyword )
			{
				Print4x5Text( keyword, x , y , colour );
			}
		}
		else
		{
			if ( MenuState == MENUSTATE_Keydef && Item == KeyItem )
			{
				Print4x5Text( LT_Undef, x , y , colour );
			}
		}
	}

}

/*===================================================================
	Procedure	:		Save values from the detail level menu items
	Input		:		pointer to menu
	Output		:		Nothing
===================================================================*/

void ExitDetailLevels( MENU * /*Menu*/ )
{
	SetGamePrefs();
}

/*===================================================================
	Procedure	:		Initialise the biker menu items
	Input		:		pointer to menu
	Output		:		Nothing
===================================================================*/
void InitBikerMenu( MENU *Menu )
{
	Config = *player_config;
	Config.bike = ValidBikeSelected( Config.bike );
	SelectedBike = Config.bike;
	InitPilotMenu( Menu );
}

void InitBikeComputerMenu( MENU * /*Menu*/ )
{
	static u_int32_t CurrentSpeechID = 0;
	BikeComputerList.selected_item = player_config->bikecomp;
	KillBikeChar( nullptr );
	UpdateSfxForBikeComputer( player_config->bikecomp );
	if ( CurrentSpeechID ) StopSfx( CurrentSpeechID );
	CurrentSpeechID = PlaySfx( SFX_BIKECOMP_EX, 1.0F );
}

void NewInitBikeMenu ( MENU * /*Menu*/)
//same as above, but also stores biker name
{
	Config = *player_config;
	Config.bike = ValidBikeSelected( Config.bike );
	SelectedBike = Config.bike;
	UpdateSfxForBiker( SelectedBike );

	InitBikeList(nullptr);

	SelectedBikeFrame = BikeChars[ BikeList.selected_item ];
	SelectedBikeScale = BikeModelScale[ BikeList.selected_item ];
}

/*===================================================================
	Procedure	:		Save values from the biker menu items
	Input		:		pointer to menu
	Output		:		Nothing
===================================================================*/
void ExitBikerMenu( MENU *Menu )
{
	{
		*player_config = Config;
		write_config( player_config, biker_config );
	}
	SetGamePrefs();	// the main config holds the pilot's name (PlayerName)

	KillBikeChar( Menu );
}


void MoveConfigFile( MENU * /*Menu*/ )
{
	if ( !PilotReName.text[ 0 ] )
	{
		// new name is empty
		PlaySfx( SFX_Error, 1.0F );
		return;
	}
	if( !strcasecmp( old_config, biker_config ) )
	{
		// name not changed
		return;
	}
	if ( !File_Exists( biker_config ) )
	{
		// the renamed pilot's file was not written: keep the old one
		PlaySfx( SFX_Error, 1.0F );
		return;
	}
	if ( !delete_file( old_config ) )
	{
		// error deleting old config
		PlaySfx( SFX_Error, 1.0F );
		return;
	}
}

/*===================================================================
	Procedure	:		Initialise the bike list menu items
	Input		:		pointer to menu
	Output		:		Nothing
===================================================================*/
void InitBikeList( MENU * /*Menu*/ )
{
	BikeList.selected_item = ValidBikeSelected( SelectedBike );
	copy_string(bike_name, sizeof( bike_name ),(char*)BikeList.item[BikeList.selected_item]);
}


// auto selects bike list and prevents box highlight.
void InitBikeListVDU( MENU *Menu )
{
	MenuState = MENUSTATE_SelectBiker;
	InitBikeList(Menu);

	AddBikeArrow( bike_name, sizeof( bike_name ), BikeList.selected_item );

	OldSelectedBike = BikeList.selected_item;

	copy_string(biker_text, sizeof( biker_text ),BikerText[BikeList.selected_item]);

}


void InitLevelSelectVDU( MENUITEM * /*Item*/ )
{
	MenuState = MENUSTATE_SelectLevelQuick;
}
/*===================================================================
	Procedure	:		Initialise the control menu items
	Input		:		pointer to menu
	Output		:		Nothing
===================================================================*/
void InitControls( MENU * /*Menu*/ )
{
	Autoleveling = Config.autolevel_rate != 0 ? true : false;

	float s = Config.mouse_x_sensitivity;
	SensitivityXSlider.value = s * fabsf(SensitivityXSlider.max - SensitivityXSlider.min);
	if (SensitivityXSlider.value < SensitivityXSlider.min) {
		SensitivityXSlider.value = SensitivityXSlider.min;
	} else if (SensitivityXSlider.value > SensitivityXSlider.max) {
		SensitivityXSlider.value = SensitivityXSlider.max;
	}

	s = Config.mouse_y_sensitivity;
	SensitivityYSlider.value = s * fabsf(SensitivityYSlider.max - SensitivityYSlider.min);
	if (SensitivityYSlider.value < SensitivityYSlider.min) {
		SensitivityYSlider.value = SensitivityYSlider.min;
	} else if (SensitivityYSlider.value > SensitivityYSlider.max) {
		SensitivityYSlider.value = SensitivityYSlider.max;
	}
}

void SetAutolevel( MENUITEM * /*item*/ )
{
	Config.autolevel_rate = ( Autoleveling ) ? 0.05F : 0.0F;
}

/*===================================================================
	Procedure	:		Save values from the controls menu items
	Input		:		pointer to menu
	Output		:		Nothing
===================================================================*/
void ExitControls( MENU * /*Menu*/ )
{
	float sX = SensitivityXSlider.value /
		fabsf(SensitivityXSlider.max - SensitivityXSlider.min);
	float sY = SensitivityYSlider.value /
		fabsf(SensitivityYSlider.max - SensitivityYSlider.min);
	Config.mouse_x_sensitivity = sX;
	Config.mouse_y_sensitivity = sY;
	ExitBikerMenu(nullptr);
}

/*===================================================================
	Procedure	:		compare string function for sorting pilot list
	Input		:		Nothing
	Output		:		Nothing
===================================================================*/
static int compare( const void *arg1, const void *arg2 )
{
	/* Compare all of both strings: */
	return strcasecmp( ( char* ) arg1, ( char* ) arg2 );
}


/*===================================================================
	Procedure	:		Initialise the pilot list
	Input		:		Nothing
	Output		:		Nothing
===================================================================*/
void InitPilotList( void )
{
	int j;
	char *fname, *bname;

	// set PilotsList to defaults
	PilotList.items = 0;
	PilotList.top_item = 0;
	PilotList.selected_item = -1;
	if ((CameraStatus == CAMERA_AtLeftVDU) || (CameraStatus == CAMERA_AtRightVDU))
		PilotList.display_items = 16;
	else
		PilotList.display_items = 8;

	if(!(fname = find_file( "pilots\\*.txt" )))
		return;

	// for each found cfg
	do{

		// the next empty pilot slot to fill in
		bname = (char*)PilotList.item[PilotList.items];

		// size of the pilot name
		j = strlen( fname ) - strlen( ".txt" );

		// if pilot name size is within boundaries and the list has room
		// (more pilot files than MAXLISTITEMS are left out of it)
		if ( j > 0 && j < MAX_PLAYER_NAME_LENGTH && PilotList.items < MAXLISTITEMS )
		{
			// set the pilot name
			memcpy( bname, fname, j );

			// set end of c string
			bname[ j ] = 0;

			// up the count of pilots
			PilotList.items++;
		}

		// get the next file
	}while(	(fname = find_next_file()) );

	// sort the pilot list
	qsort( (void *)PilotList.item, (size_t) PilotList.items, sizeof( PilotList.item[ 0 ] ), compare );

	// for each pilot
	for ( j = 0; j < PilotList.items; j++ )
	{
		//
		if ( !strcasecmp( (char*)PilotList.item[ j ], biker_name ) )
			PilotList.selected_item = j;
	}

	// if selected pilot is ????
	if ( PilotList.selected_item >= PilotList.top_item + PilotList.display_items )

		// ???
		PilotList.top_item = PilotList.selected_item - PilotList.display_items + 1;

	// close the find handle
	find_close();

	// delete function
	PilotList.FuncDelete = DeletePilot;

}

/*===================================================================
	Procedure	:		Initialise the pilot name
	Input		:		Nothing
	Output		:		Nothing
===================================================================*/
void InitPilotName( MENU * /*menu*/ )
{

	// back up current config
	copy_string( old_config, sizeof( old_config ), biker_config );

	// copy in default name
	copy_string( PilotName.text, sizeof( PilotName.text ), DEFAULT_NEWNAME );

	//
	PilotName.insert_pos = strlen( PilotName.text );

	// set play name length limitation
	PilotName.limit_length = MAX_PLAYER_NAME_LENGTH - 1;

	//
	KillBikeChar( nullptr );

}


/*===================================================================
	Procedure	:		Save values from the pilot name
	Input		:		pointer to pilot name menu item
	Output		:		Nothing
===================================================================*/

void SetPilotName( MENUITEM * /*item*/ )
{
	FILE *f;
	u_int16_t tempbike;
	static char filepath[ 255 ];

	// abort if pilot name empty
	if ( !strlen( PilotName.text ) )
		return;

	// path to the cfg file
	if( snprintf( filepath, sizeof( filepath ), "pilots\\%s.txt", PilotName.text ) >= (int) sizeof( filepath ) )
	{
		PlaySfx( SFX_Error, 1.0F );	// a name too long for its file
		return;
	}

	// open the new/existing file to cfg open
	f = file_open( filepath, "r" );

	// if cfg found report error
	// since we want to create a new pilot
	if ( f )
	{

		// close it
		fclose( f );

		// play an error sound
		PlaySfx( SFX_Error, 1.0F );

		// file allready exists !!!
		return;

	}

	//
	InitBikerName( PilotName.text );

	// set the default config
	*player_config = default_config;

	// set the pilot name
	copy_string( player_config->name, sizeof( player_config->name ), PilotName.text );

	// re-initialize joystick to remove any existing settings
	ReInitJoysticks();

	// set the default joystick settings
	DefaultJoystickSettings( player_config );

	//
	Config = *player_config;

	//
	Config.bike = ValidBikeSelected( Config.bike );

	// write the cfg file
	write_config( player_config, biker_config );

	//
	tempbike = SelectedBike;

	//
	SelectedBike = Config.bike;

	// if config bike and selected bike are not the same
	// then swap displayed bike
	if ( tempbike != SelectedBike )
	{

		//
		GetBikeDetails(SelectedBike, nullptr );

		// make a biker sound
		UpdateSfxForBiker( SelectedBike );

		// show the bike model
		ShowHoloModel( BikeModelLookup[ SelectedBike ] );

	}

	// re-initialize the biker list
	InitPilotList();

	// were done back out of menu
	if (CurrentMenu == &MENU_NEW_NewPlayer)
		MenuBack();

}


/*===================================================================
	Procedure	:		Save values from the pilot name
	Input		:		pointer to pilot name menu item
	Output		:		Nothing
===================================================================*/
void SetPilotNameInGame( MENUITEM * /*item*/ )
{
	FILE *f;
	static char fname[ 255 ];

	if ( !strlen( PilotNameInGame.text ) )
		return; // abort if pilot name empty

	if( snprintf( fname, sizeof( fname ), "pilots\\%s.txt", PilotNameInGame.text ) >= (int) sizeof( fname ) )
	{
		PlaySfx( SFX_Error, 1.0F );	// a name too long for its file
		return;
	}

	f = file_open( fname, "r" );
	if ( f )
	{
		fclose( f );
		PlaySfx( SFX_Error, 1.0F );
		return; // config file already exists with that name (should display error message)
	}

	InitBikerName( PilotNameInGame.text );
	*player_config = default_config;
	copy_string( player_config->name, sizeof( player_config->name ), PilotNameInGame.text );
	ReInitJoysticks();
	DefaultJoystickSettings( player_config );
	Config = *player_config;
	Config.bike = ValidBikeSelected( Config.bike );
	write_config( player_config, biker_config );
	SelectedBike = Config.bike;
	GetBikeDetails(SelectedBike, nullptr );
	UpdateSfxForBiker( SelectedBike );

	InitPilotList();
}


/*===================================================================
	Procedure	:		Initialise the pilot name
	Input		:		Nothing
	Output		:		Nothing
===================================================================*/
void InitPilotReName( MENU * /*menu*/ )
{
	copy_string( old_config, sizeof( old_config ), biker_config );
	copy_string( PilotReName.text, sizeof( PilotReName.text ), DEFAULT_NEWNAME );
	PilotReName.insert_pos = strlen( PilotReName.text );
	PilotReName.limit_length = MAX_PLAYER_NAME_LENGTH - 1;

	KillBikeChar( nullptr );
}


/*===================================================================
	Procedure	:		Save values from the pilot name
	Input		:		pointer to pilot name menu item
	Output		:		Nothing
===================================================================*/
void RenamePilotName( MENUITEM * /*item*/ )
{
	FILE *f;
	u_int16_t tempbike;
	static char fname[ 255 ];
	USERCONFIG renamed;

	if ( !strlen( PilotReName.text ) )
		return; // abort if pilot name empty

	if( snprintf( fname, sizeof( fname ), "pilots\\%s.txt", PilotReName.text ) >= (int) sizeof( fname ) )
	{
		PlaySfx( SFX_Error, 1.0F );	// a name too long for its file
		return;
	}

	f = file_open( fname, "r" );
	if ( f )
	{
		fclose( f );
		PlaySfx( SFX_Error, 1.0F );
		return; // config file already exists with that name (should display error message)
	}
	// write the pilot under its new name first (fname, the path
	// InitBikerName gives it); rename it only if that worked, so a pilot
	// whose new file cannot be written (on the 3DS SD card) stays as it was
	renamed = *player_config;
	copy_string( renamed.name, sizeof( renamed.name ), PilotReName.text );
	if ( !write_config( &renamed, fname ) )
	{
		PlaySfx( SFX_Error, 1.0F );
		return;
	}
	InitBikerName( PilotReName.text );
	*player_config = renamed;
	Config = *player_config;
	Config.bike = ValidBikeSelected( Config.bike );
	// the main config names the current pilot (PlayerName): save it now,
	// before MoveConfigFile deletes the old file, so a restart without
	// leaving the menu still finds the renamed pilot
	SetGamePrefs();
	tempbike = SelectedBike;
	SelectedBike = Config.bike;

	if ( tempbike != SelectedBike )
	{
		// need to swap displayed bike
		GetBikeDetails(SelectedBike, nullptr );
		UpdateSfxForBiker( SelectedBike );
		ShowHoloModel( BikeModelLookup[ SelectedBike ] );
	}

	InitPilotList();

	if (CurrentMenu == &MENU_NEW_NewPlayer)
		MenuBack();
}


/*===================================================================
	Procedure	:		Initialise the pilot menu items
	Input		:		pointer to menu
	Output		:		Nothing
===================================================================*/
void InitPilotMenu( MENU * /*Menu*/ )
{
	InitPilotName(nullptr);
	InitPilotList();
}

// as above, but auto selects list and highlights current player.
void InitVDUPilotMenu ( MENU *Menu )
{

	MENUITEM *Item;


	for( Item = Menu->Item ; Item->x >= 0 ; Item++ )
	{
		if (Item->Variable == &PilotList)
			CurrentMenuItem = Item;
	}

	MenuState = MENUSTATE_SelectPlayer;
	InitPilotList();
}

void GetBikeDetails(int Bike, MENUITEM * /*item*/)
{

	SelectedBikeFrame = BikeChars[ Bike ];
	SelectedBikeScale = BikeModelScale[ Bike ];
	copy_string(bike_name, sizeof( bike_name ),(char*)BikeList.item[ Bike ]);
	if ( WhoIAm != (u_int8_t) -1 )
		Ships[ WhoIAm ].BikeNum = Bike;
}

/*===================================================================
	Procedure	:		Save values from the pilot menu items
	Input		:		pointer to menu
	Output		:		Nothing
===================================================================*/
void SelectPilot( MENUITEM *item )
{
	if ( PilotList.selected_item >= 0 && PilotList.selected_item < PilotList.items )
	{
		InitBikerName( (char*)PilotList.item[ PilotList.selected_item ] );
		read_config( player_config, biker_config );

		if ( player_config->bike > ( BikeList.items - 1 ) )
		{
			player_config->bike = 0;
		}

		Config = *player_config;
		Config.bike = ValidBikeSelected( Config.bike );
		SelectedBike = Config.bike;
		if (SelectedBike > ( BikeList.items - 1 ) )
			SelectedBike = 0;
		UpdateSfxForBiker( SelectedBike );


		GetBikeDetails(SelectedBike, item);
	}
}

void SelectTeamList( MENUITEM *Item )
{
	MENUITEM *NewItem;

	TeamNumber[WhoIAm] = *((int *)Item->Value);

	// move cursor to ready button...
	for( NewItem = CurrentMenu->Item ; NewItem->x >= 0 ; NewItem++ )
	{	if( NewItem->FuncDraw == DrawReadyButton )
		{
			CurrentMenuItem = NewItem;
			break;
		}
	}
}

/*===================================================================
	Procedure	:		Selects a list menuitem
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void SelectList( MENUITEM *Item )
{
	PreListItem = Item;
	PreListMenu = CurrentMenu;
	CurrentList = (LIST *)(Item->Variable);
	CurrentList->Static = false;
	CurrentListItem = Item;
	if( CurrentList->items == 0 )
	{
		CurrentList = nullptr;
		return;
	}
	MenuState = MENUSTATE_List;
	OriginalSelection = CurrentList->selected_item;
	if ( CurrentList->selected_item >= 0 && CurrentList->selected_item < CurrentList->items )
	{
		if ( CurrentList->selected_item < CurrentList->top_item
			|| CurrentList->selected_item >= CurrentList->top_item + CurrentList->display_items )
		{
			if ( CurrentList->items <= CurrentList->display_items )
				CurrentList->top_item = 0;
			else if ( CurrentList->selected_item + CurrentList->display_items <= CurrentList->items )
				CurrentList->top_item = CurrentList->selected_item;
			else
				CurrentList->top_item = CurrentList->items - CurrentList->display_items + 1;
		}
	}
	SearchKey( 0 ); // empty search string

}


/*===================================================================
	Procedure	:		Draw a list menuitem
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void DrawList( MENUITEM *Item )
{
	int x;
	int y;
	LIST *l;
	int j;
	int it;
	int colour;

	l = (LIST *)(Item->Variable);

	if ( l->FuncInfo )
		l->FuncInfo( l );

	x = (int) ( ( Item->x >> 1 ) * ModeScaleX );
	y = (int) ( ( Item->y >> 1 ) * ModeScaleY );

	if ( !l )
		return;

	Print4x5Text( (char*)Item->StrPnt, x , y , InGameMenuColour );
	x += (int) ( ( 16 >> 1 ) * ModeScaleX );
	for ( j = 0; j < l->display_items; j++ )
	{
		it = l->top_item + j;
		if ( it >= l->items )
			break;
		if ( it == l->selected_item )
			colour = ( MenuState == MENUSTATE_List && CurrentList == l ) ? ( SelectionColour() ) : 1;
		else
			colour = InGameMenuColour;
		y += (int) ( (16 >> 1) * ModeScaleY );
		Print4x5Text( (char*)l->item[ it ], x , y , colour );
	}
}

/*===================================================================
	Procedure	:		List navigation/selection routines
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void SelectListPrev( LIST *l )
{
	if ( l->selected_item > 0 )
		l->selected_item--;
	if ( l->selected_item < l->top_item )
		l->top_item = l->selected_item;
}

void SelectListNext( LIST *l )
{
	if ( l->selected_item < l->items - 1 )
		l->selected_item++;
	if ( l->selected_item >= l->top_item + l->display_items )
		l->top_item = l->selected_item - l->display_items + 1;
}

void SelectListNextPage( LIST *l )
{
	if ( l->selected_item + l->display_items - 1 < l->items - 1 )
	{
		l->selected_item += l->display_items - 1;
		if ( l->items <= l->display_items )
			l->top_item = 0;
		else if ( l->top_item + l->display_items - 1 < l->items - 1 )
			l->top_item += l->display_items - 1;
		else
			l->top_item = l->items - l->display_items + 1;
	}
	else
	{
		l->selected_item = l->items - 1;
		if ( l->selected_item >= l->top_item + l->display_items )
			l->top_item = l->selected_item - l->display_items + 1;
	}
}

void SelectListPrevPage( LIST *l )
{
	if ( l->selected_item - ( l->display_items - 1 ) > 0 )
	{
		l->selected_item -= l->display_items - 1;
		if ( l->items <= l->display_items )
			l->top_item = 0;
		else if ( l->top_item - ( l->display_items - 1 ) > 0 )
			l->top_item -= l->display_items - 1;
		else
			l->top_item = 0;
	}
	else
	{
		l->selected_item = 0;
		if ( l->selected_item < l->top_item )
			l->top_item = l->selected_item;
	}
}

void SelectListHome( LIST *l )
{
	l->selected_item = 0;
	if ( l->selected_item < l->top_item )
		l->top_item = l->selected_item;
}

void SelectListEnd( LIST *l )
{
	l->selected_item = l->items - 1;
	if ( l->selected_item >= l->top_item + l->display_items )
		l->top_item = l->selected_item - l->display_items + 1;
}


void SelectListSearch( LIST *l, char *keyword )
{
	int next;
	int wrap;
	int item;
	int keyword_len;

	if ( !keyword )
		return;
	keyword_len = strlen( keyword );
	if ( !keyword_len )
		return;
	next = -1;
	wrap = -1;
	for ( item = 0; item < l->items; item++ )
	{
		if ( ( item >= l->selected_item ) && ( next == -1 ) && !strncasecmp( (char*)l->item[ item ], keyword, keyword_len ) )
		{
			next = item;
		}
		if ( ( item < l->selected_item ) && ( wrap == -1 ) && !strncasecmp( (char*)l->item[ item ], keyword, keyword_len ) )
		{
			wrap = item;
		}
	}
	if ( next != -1 )
	{
		l->selected_item = next;
	}
	else if ( wrap != -1 )
	{
		l->selected_item = wrap;
	}
	else
	{
		SearchKey( 0 );
	}
	if ( l->items <= l->display_items )
		l->top_item = 0;
	else if ( l->selected_item < l->top_item )
		l->top_item = l->selected_item;
	else if ( l->selected_item >= l->top_item + l->display_items )
	{
		if ( l->selected_item + l->display_items < l->items )
			l->top_item = l->selected_item;
		else
			l->top_item = l->items - l->display_items + 1;
	}
}

void CancelListSelection( LIST *l )
{

	l->selected_item = OriginalSelection;
	if ( l->selected_item > 0 && l->selected_item < l->items )
	{
		if ( l->selected_item < l->top_item )
			l->top_item = l->selected_item;
		if ( l->selected_item >= l->top_item + l->display_items )
			l->top_item = l->selected_item - l->display_items + 1;
	}
}

/*===================================================================
	Procedure	:		Selects a text menuitem
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/

void MenuEnterTextInputState(int state)
{
	MenuState = (MENUSTATE)state;
	// TODO is this right ?
#ifndef __3DS__
	SDL_StartTextInput();
#endif
}

#ifdef __3DS__
namespace {

/* The text-entry request SelectText made (one instance, g_text_request): its
 * ticket (0 = none), the field it types into and the menu it was made from.
 * MenuProcess takes the result for that ticket only, and MenuTextInputWanted
 * tells keyboard_3ds.cpp to drop the request once the field is no longer
 * being edited, so a late result can never type into another field or into
 * a menu that has gone (a host leaving, a level starting). */
class MenuTextRequest {
	public:
	void begin( MENUITEM *item, MENU *menu, u_int32_t t ) { ticket_id = t; field = item; origin = menu; }
	void clear() { ticket_id = 0; field = nullptr; origin = nullptr; }
	u_int32_t ticket() const { return ticket_id; }
	bool wanted( u_int32_t t ) const
	{
		return t && t == ticket_id && field && TextItem == field && CurrentMenu == origin
			&& ( MenuState == MENUSTATE_Text || MenuState == MENUSTATE_Text2 );
	}

	private:
	u_int32_t ticket_id = 0;
	MENUITEM *field = nullptr;
	MENU *origin = nullptr;
};

MenuTextRequest g_text_request;

}

bool MenuTextInputWanted( u_int32_t ticket ) { return g_text_request.wanted( ticket ); }

bool TextEntrySessionLiveNow( void )
{
	return TextEntrySessionLive( MyGameStatus, network_state, network_players.length );
}

/* Chat is for a network match in play: a session is live (the single-player
 * game uses STATUS_SinglePlayer, never STATUS_Normal) and no menu is up. */
bool ChatEntryAvailable( void )
{
	return MyGameStatus == STATUS_Normal && !CurrentMenu && TextEntrySessionLiveNow();
}

/* What the send-message key does on PC (control_ship): the quick-text menu,
 * whose auto-selected field asks for text entry and whose SendQuickText
 * sends it and closes the menu. */
void OpenChatEntry( void )
{
	if ( ChatEntryAvailable() )
		MenuRestart( &MENU_QuickTextSend );
}
#endif

void SelectText( MENUITEM *Item )
{
	TEXT *t;
	MenuEnterTextInputState(MENUSTATE_Text);
	TextItem = Item;
	t = (TEXT *)(Item->Variable);
	OriginalText = *t;
	t->insert_pos = strlen( t->text );
#ifdef __3DS__
	/* No keyboard: ask for text entry (the system keyboard, or in a network
	 * session the game-rendered editor). MenuProcess finishes the field with
	 * its result. The limit is what TextType will keep: limit_length, and
	 * never more than the buffer less TextType's two spare bytes. */
	{
		int max_len = (int)sizeof( t->text ) - 2;
		if ( t->limit_length > 0 && t->limit_length < max_len )
			max_len = t->limit_length;
		g_text_request.begin( Item, CurrentMenu,
			platform_text_input_begin( (const char *)Item->StrPnt, t->text, max_len, t->FuncType == TypeFileName ) );
	}
#endif
}

void SelectFlatMenutext( MENUITEM *Item )
{
	TEXT *t;
	t = (TEXT *)(Item->Variable);
	SelectText ( Item );
	MenuEnterTextInputState(MENUSTATE_Text2);
	t->VDU_insert_pos = 0;
	TextType (t, 0);	// ensures VDU cursor is placed in correct position
	Item->TextInfo[0]->highlighttype = HighlightType::Static;
}


/*===================================================================
	Procedure	:		Draw a text menuitem
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void DrawTextItem( MENUITEM *Item )
{
	int x;
	int y;
	TEXT *t;
	int tx;
	int colour;
	char MessageBuff[150];
	int z,MAX;

	// calculate the start position for the text
	x = (int) ( ( Item->x >> 1 ) * ModeScaleX );
	y = (int) ( ( Item->y >> 1 ) * ModeScaleY );

	// print the initial message (e.g., "whisper message: ") and get
	// the start x position for the user text
	tx = Print4x5Text( (char*)Item->StrPnt, x , y , InGameMenuColour );

	// get the text message
	t = (TEXT *)(Item->Variable);

	// get the maximum number of characters we can print on a line
	MAX = floorf((render_info.window_size.cx-tx-(FontWidth*3.0))/FontWidth);
	if(MAX < 10) MAX = 10;
	else if(MAX > 149) MAX = 149;

	// display each line of text
	for(z=0; z*MAX < t->insert_pos; z++)
	{
		copy_string( MessageBuff, MAX + 1, &t->text[MAX*z] );	// one line: at most MAX characters
		Print4x5Text( &MessageBuff[0], tx, y + (z*(FontHeight+16)), 1);
	}

	// show the flashing cursor at the end of the text
	if(z > 0) z--;
	if ( MenuState == MENUSTATE_Text && TextItem == Item )
	{
		char hilite[2] = { 0, 0 };
		x = tx + ((t->insert_pos - z*MAX)  *FontWidth);
		hilite[ 0 ] = t->text[ t->insert_pos ];
		if ( !hilite[ 0 ] )
			hilite[ 0 ] = '0';
		colour = SelectionColour();
		Print4x5Text( hilite, x, y + (z*(FontHeight+16)), colour );
	}
}


/*===================================================================
	Procedure	:		Text editing routines
	Input		:		MENUITEM * Item...
	Output		:		Nothing
===================================================================*/
void GetVduTextFormattingInfo (TEXT *t)
{
	t->VDU_insert_pos = 0;

	TextItem->TextInfo[1]->text = (u_int8_t*)t->text;
	PrintTextItem( TextItem->TextInfo[1] );

	while ((TextItem->TextInfo[1]->endpoint[0] - TextItem->TextInfo[1]->startpoint[0]) < t->insert_pos - t->VDU_insert_pos - 1)
	{
		t->VDU_insert_pos++;
		TextItem->TextInfo[1]->text = (u_int8_t*)&t->text[t->VDU_insert_pos];
		PrintTextItem( TextItem->TextInfo[1] );
	}

	// ensure text is displayed instantly...
	TextItem->TextInfo[1]->currentchar[0] = TextItem->TextInfo[1]->endpoint[0] - TextItem->TextInfo[1]->startpoint[0] + 1;
}


void TextLeft( TEXT *t )
{
	if ( t->insert_pos > 0 )
		t->insert_pos--;
}

void TextRight( TEXT *t )
{
	if ( t->insert_pos < (int) strlen( t->text ) )
		t->insert_pos++;
}

void TextType( TEXT *t, char c )
{
	int len;

	len = strlen( t->text );
	if ( t->FuncType )
		c = t->FuncType( t, c );
	if ( c && ( len < (int)(sizeof( t->text )-2) )
		&& ( !t->limit_length || ( len < t->limit_length ) ) )
	{
		memmove( t->text + t->insert_pos + 1, t->text + t->insert_pos, strlen( t->text ) - t->insert_pos + 1);
		t->text[ t->insert_pos ] = c;
		t->insert_pos++;
	}
}

void TextBackspace( TEXT *t )
{
	if ( t->insert_pos > 0 )
	{
		memmove( t->text + t->insert_pos - 1, t->text + t->insert_pos, strlen( t->text ) - t->insert_pos + 1 );
		t->insert_pos--;
	}

}

void TextDelete( TEXT *t )
{
	memmove( t->text + t->insert_pos, t->text + t->insert_pos + 1, strlen( t->text ) - t->insert_pos );
}

void TextClear( TEXT *t )
{
	t->text[ 0 ] = 0;
	t->insert_pos = 0;

}

void TextHome( TEXT *t )
{
	t->insert_pos = 0;
}

void TextEnd( TEXT *t )
{
	t->insert_pos = strlen( t->text );
}

void TextEnter( MENUITEM *item )
{
	TEXT *t;

	t = (TEXT *)(TextItem->Variable);
	if ( t->FuncSet )
	{
		t->FuncSet( item );
	}
}

void TextCancel( TEXT *t )
{
	*t = OriginalText;

	if (MenuState == MENUSTATE_Text2)
	{
		TextItem->TextInfo[1]->text = (u_int8_t*)t->text;
		PrintTextItem( TextItem->TextInfo[1] );
	}
}

void InitBikerName( char *name )
{

	// copy biker name into biker_name
	copy_string( biker_name, sizeof( biker_name ), name );

	// set the biker config (a pilot file named by hand can be too long)
	if( snprintf( biker_config, sizeof( biker_config ), "pilots\\%s.txt", name ) >= (int) sizeof( biker_config ) )
		DebugPrintf( "InitBikerName: pilot name too long for its config path: %s\n", name );

	// remember the pilot in the config (PlayerName)
	config_set_str("PlayerName",&biker_name[0]);

	// tell everyone else in multiplayer
	set_my_player_name();

	// tell everyone in the game that my player name has changed
	network_set_player_name(&biker_name[0]);

}


/********************************************\
|
|  Sets up the default selected pilot
|    Uses the config's PlayerName (the last pilot used).
|    Then looks for first cfg file found.
|
\********************************************/

void GetDefaultPilot(void)
{

	// pointer to a char
	char * strptr;

	// holds the pilot name
	char pilot_name[256] = "";

	// size
	int size = sizeof( pilot_name );

	// did we find a player name ?
	bool found = false;

	config_get_strncpy( &pilot_name[0], size, "PlayerName", "" );

	// the last pilot used, from the config
	if ( strlen(pilot_name) )

		// found
		found = true;

	// no PlayerName in the config
	else
	{
		char * name;
		if( (name = find_file( "Pilots\\*.txt" )))
		{
			copy_string( &pilot_name[0], sizeof( pilot_name ), name );

			// remove the .cfg
			strptr = strrchr( pilot_name , '.' );
			if ( strptr != nullptr )
				*strptr = 0;

			// found
			found = true;

			// close the find handle
			find_close();
		}
	}

	// if found
	if ( found )

		// initialize this biker
		InitBikerName( pilot_name );

	// read in the biker config
	read_config( player_config, biker_config );

	// if the bike selected is not valid
	if ( player_config->bike > ( BikeList.items - 1 ) )

		// default it to the first bike
		player_config->bike = 0;

	// set the config
	Config = *player_config;

	// set the bike selected
	Config.bike = ValidBikeSelected( Config.bike );

	// set the bike selected
	SelectedBike = Config.bike;

	// if the bike selected is not valid
	if (SelectedBike > ( BikeList.items - 1 ) )

		// default it to the first bike
		SelectedBike = 0;

}

void InitStartMenu( MENU * /*Menu*/ )
{
}


void ExitInGameMenu( MENU * /*Menu*/ )
{
	input_grab( true );
}


void InitInGameMenu( MENU *Menu )
{
	MENUITEM *item;

	if ( ! render_info.fullscreen )
		input_grab( false );

	for ( item = Menu->Item; item->x >= 0; item++ )
	{
		if(!item)
			continue;
		if ( item->Value == &MENU_LoadSavedGame || item->Value == &MENU_SaveGame )
		{
			if ( MyGameStatus != STATUS_Normal ) // normal -> multiplayer game, so !normal -> single player
			{
				item->FuncSelect = MenuChange;
				item->FuncDraw = MenuItemDrawName;
			}
			else
			{
				item->FuncSelect = nullptr;
				item->FuncDraw = nullptr;
			}
		}

		else if ( item->Value == &MENU_Save || item->Value == &MENU_DebugMode )
		{
			if ( DebugViews.DebugInfo )
			{
				item->FuncSelect = MenuChange;
				item->FuncDraw = MenuItemDrawName;
			}
			else
			{
				item->FuncSelect = nullptr;
				item->FuncDraw = nullptr;
			}
		}

		if ( item->FuncSelect == SelectQuitCurrentGame )
			item->StrPnt = (u_int8_t*)LT_QuitToMainMenu/*"Quit to Main Menu"*/;

		if ( item->Value == &MENU_LevelSelect )
		{
			item->FuncSelect = MenuChange;
			item->FuncDraw = MenuItemDrawName;
		}


		if ( item->FuncSelect == GoToStats )
		{
			item->FuncSelect = nullptr;
			item->FuncDraw = nullptr;
		}

		// only display host options if you are the host
		if ( item->Value == &MENU_Host_Options )
		{
			if ( IsHost )
			{
				item->FuncSelect = MenuChange;
				item->FuncDraw = MenuItemDrawName;
			}
			else
			{
				item->FuncSelect = nullptr;
				item->FuncDraw = nullptr;
			}
		}
	}
}

void InitDebugMode( MENU *Menu )
{
	MENUITEM *item;
	for ( item = Menu->Item; item->x >= 0; item++ )
	{
		if (
			item->Value == &ScreenSaving ||
			item->Value == &DebugViews.OldNodeCube ||
			item->Value == &DebugViews.NodeCube ||
			item->Value == &DebugViews.NodeCubeType
			)
		{
			if ( DebugViews.DebugInfo )
			{
				item->FuncSelect = SelectToggle;
				item->FuncDraw = DrawToggle;
			}
			else
			{
				item->FuncSelect = nullptr;
				item->FuncDraw = nullptr;
			}
		}
	}
}

char *SearchKey( char c )
{
	static char search_key[ 256 ] = "";
	static int len = 0;
	static int last_time = 0;
	int this_time;

	this_time = SDL_GetTicks();
	if ( this_time - last_time > 300 )
	{
		len = 0;
	}
	if ( c )
	{
		search_key[ len ] = c;
		search_key[ len + 1 ] = 0;
		len++;
	}
	else
	{
		len = 0;
		search_key[ 0 ] = 0; // kill search key
	}
	last_time = this_time;

	return ( search_key[ 0 ] ) ? search_key : nullptr;
}


void SelectQuit( MENUITEM * /*Item*/ )
{
	if(IsHost && NetCfg.tracker_enabled)
		send_tracker_finished( NetCfg.tracker_server, NetCfg.tracker_port );
	SetGamePrefs();
	MyGameStatus = STATUS_QuittingFromTitles;
	MenuAbort();
}


/* init */
void InitMultiplayerHostVDUPeerPeer( MENU * /*Menu*/ )
{
	int selected_level = -1;
	int i;
	char level_name[64];

	config_get_strncpy( &level_name[0], 64, "LevelName", "ship" );

	if( level_name[0] != 0 )
	{
		DebugPrintf("level select: config says last level was %s\n",level_name);
		DebugPrintf("level select: finding level by name in %d items\n",LevelList.items);
		for ( i = 0; i < LevelList.items; i++ )
		{
			if ( !strncasecmp( (char*)LevelList.item[ i ], level_name, 7 ) )
			{
				DebugPrintf("level select: found last level at index %d\n",i);
				selected_level = (u_int16_t) i;
				break;
			}
		}
	}
	else
	{
		DebugPrintf("level select: config contained empty/missing LevelName\n");
	}

	if(selected_level == -1)
	{
		selected_level = 0;
		DebugPrintf("level select: could not find the level defaulting to level 0\n");
	}

	DebugPrintf("level select: using level %d\n",(int)selected_level);

	// load the multiplayer levels into the global
	if ( !InitLevels( MULTIPLAYER_LEVELS ) )
	{
		Msg( "No multiplayer levels" );
		PrintErrorMessage (LT_NoLevelsInstalled, 1, nullptr, ERROR_USE_MENUFUNCS );
		return;
	}

	// reset the selected level
	LevelList.selected_item = selected_level;

	// set the selected level to the last level played
	NewLevelNum = LevelList.selected_item;

	// load level names to be displayed in the list
	LoadLevelText( nullptr );

	// copy in my valid pickups
	memset( PickupValid, 0, sizeof(PickupValid) );
	memmove( PickupValid, MyPickupValid, sizeof(PickupValid) );//memcpy

}

/* exit */
void ExitMultiplayerHostVDUPeerPeer ( MENU * /*Menu*/ )
{
	// save any changes to multi player prefrences
	SetGamePrefs();
}

void RedrawMultiplayerHostVDUPeerPeer( int * /*i*/ )
{
	copy_string( GameTypeName, sizeof( GameTypeName ), GameTypeNameTable[ GameType ] );
	config_set_str( "LevelName", (char*)LevelList.item[ LevelList.selected_item ] );
}

void LoadLevelText( MENU * /*Menu*/ )
{
	FILE *f;
	char *newlinechar;

	f = file_open( MissionTextNames[ NewLevelNum ], "r" );

	if ( !f )
	{
		SelectedLevelText[ 0 ] = 0;
		copy_string( SelectedLevel, sizeof( SelectedLevel ), (char*)LevelList.item[ NewLevelNum ] );
		return;
	}

	// read level name
	if ( !fgets( SelectedLevel, MAX_LEVEL_NAME_LENGTH, f ) )
	{
		// if error ( as oposed to end of file )
		if ( ferror( f ) != 0 )
		{
			SelectedLevel[ 0 ] = 0;
			copy_string( SelectedLevel, sizeof( SelectedLevel ), (char*)LevelList.item[ NewLevelNum ] );
			fclose( f );
			return;
		}
	}

	// remove newline char, if any
	newlinechar = strchr( SelectedLevel, '\n' );
	if ( newlinechar )
		*newlinechar = 0;


	// read mission text
	if ( !fgets( SelectedLevelText, MAX_LEVEL_TEXT_LENGTH, f ) )
	{
		// if error ( as oposed to end of file )
		if ( ferror( f ) != 0 )
		{
			SelectedLevelText[ 0 ] = 0;
			fclose( f );
			return;
		}
	}

	// remove newline char, if any
	newlinechar = strchr( SelectedLevelText, '\n' );
	if ( newlinechar )
		*newlinechar = 0;

	fclose( f );
}

void GetSavedGameData( void )
{
	struct filetime ftime;
	FILE	*	fp;
	char		buf[ 256 ];
	char		biker[ 256 ];
	int8_t		filename[ 256 ];
	int16_t		Hours, Minutes, Seconds;
	int16_t		KilledEnemiesNum, InitEnemiesNum;
	char *ext;
	u_int32_t		MagicNumber;
	u_int32_t		VersionNumber;

	CurrentSavedGameDate[0] = 0;
	CurrentSavedGameLevel[0] = 0;
	CurrentSavedGameTimeLevelPlayed[0] = 0;
	CurrentSavedGameEnemiesKilled[0] = 0;

	copy_string( (char*)filename, sizeof( filename ), SaveGameFileName( LoadSavedGameList.selected_item ) );

	if ( file_time( (char*)filename, &ftime ) )
		snprintf( CurrentSavedGameDate, sizeof( CurrentSavedGameDate ), "saved %d-%d-%d at %2d:%02d", ftime.month, ftime.day, ftime.year, ftime.hour, ftime.minute );
	else
	{
		snprintf( CurrentSavedGameDate, sizeof( CurrentSavedGameDate ), "%s", SavedGameInfo( LoadSavedGameList.selected_item ) );
	}

	fp = file_open( (char*)filename, "r" );

	if( fp )
	{
		file_read( &MagicNumber, sizeof( u_int32_t ), 1, fp );
		file_read( &VersionNumber, sizeof( u_int32_t ), 1, fp );

		bool ok = MagicNumber == MAGIC_NUMBER && VersionNumber == LOADSAVE_VERSION_NUMBER
			&& file_read_cstring( fp, buf, sizeof( buf ) )
			&& file_read_cstring( fp, biker, sizeof( biker ) );

		file_read( &Hours, sizeof( Hours ), 1, fp );
		file_read( &Minutes, sizeof( Minutes ), 1, fp );
		file_read( &Seconds, sizeof( Seconds ), 1, fp );
		file_read( &InitEnemiesNum, sizeof( InitEnemiesNum ), 1, fp );
		file_read( &KilledEnemiesNum, sizeof( KilledEnemiesNum ), 1, fp );
		ok = ok && file_read_ok( fp );

		fclose( fp );

		if( !ok )
		{
			snprintf( CurrentSavedGameLevel, sizeof( CurrentSavedGameLevel ), SAVED_GAME_DAMAGED_INFO );
		}
		else
		{
			snprintf( CurrentSavedGameLevel, sizeof( CurrentSavedGameLevel ), LT_LevelName/*"level name: %s"*/, GetMissionName( buf ) );
			if ( strcasecmp( biker, DEFAULT_PLAYER_NAME ) )
				format_display_text( CurrentSavedGameTimeLevelPlayed, sizeof( CurrentSavedGameTimeLevelPlayed ), LT_LevelPlayedFor1/*"%s played for %hd mins %hd secs"*/, biker, Hours * 60 + Minutes, Seconds );
			else
				snprintf( CurrentSavedGameTimeLevelPlayed, sizeof( CurrentSavedGameTimeLevelPlayed ), LT_LevelPlayedFor2/*"played for %hd mins %hd secs"*/, Hours * 60 + Minutes, Seconds );
			snprintf( CurrentSavedGameEnemiesKilled, sizeof( CurrentSavedGameEnemiesKilled ), LT_EnemiesKilled/*"enemies killed: %hd of %hd"*/, KilledEnemiesNum, InitEnemiesNum );
		}
	}

	ext = strstr( (char*)filename, SAVEGAME_EXTENSION );
	if( !ext )
		return;
	copy_string( ext, sizeof( filename ) - (size_t)( ext - (char*)filename ), SAVEGAMEPIC_EXTENSION );

	if ( File_Exists( (char*)filename ) )
	{
		LoadSavedGamePic( (char*)filename );
	}else
	{
		// ensure normal tv is displayed
		Models[ BackgroundModel[ TITLE_MODEL_MenuTVDummy ] ].Visible = 0;
		Models[ BackgroundModel[ TITLE_MODEL_MenuTV ] ].Visible = 1;
	}
}

void InitTitleLoad( MENU * /*Menu*/ )
{
	InitSinglePlayerGame( nullptr );
	InitLoadSavedGameList( nullptr );

	if ( LevelList.items )
	{
		// if no saved games, go to error screen
		if ( !LoadSavedGameList.items )
		{
			PrintErrorMessage (LT_NoSavedGamesFound/*"no saved games found"*/, 1, nullptr, ERROR_DONTUSE_MENUFUNCS);
		}else
		{
			MenuState = MENUSTATE_SelectSavedGame;
			GetSavedGameData();
		}
	}
}

void ExitTitleLoad( MENU * /*Menu*/ )
{
	// display proper tv
	Models[ BackgroundModel[ TITLE_MODEL_MenuTVDummy ] ].Visible = 0;
	Models[ BackgroundModel[ TITLE_MODEL_MenuTV ] ].Visible = 1;

}

void InitSinglePlayerGame( MENU * /*Menu*/ )
{
	if ( !InitLevels( SINGLEPLAYER_LEVELS ) && !InitLevels( DEFAULT_LEVELS ) )
	{
		PrintErrorMessage (LT_NoSinglePlayerLevelsInstalled, 1, nullptr, ERROR_USE_MENUFUNCS );
		return;
	}
	Lives = 5;
}

void SelectQuitCurrentGame( MENUITEM * /*Item*/ )
{
	// If the host is performing transfer of stuff to other players wait until hes finished before he quits..
	if( HostDuties )
	{
		if( IsHost )
		{
			WaitingToQuit = true;
			return;
		}
	}
	if(IsHost && NetCfg.tracker_enabled)
		send_tracker_finished( NetCfg.tracker_server, NetCfg.tracker_port );
	MyGameStatus = STATUS_QuitCurrentGame;
}

void AddBikeArrow( char *name, size_t size, int num )
{
	int i;
	bool leftarrow = false;
	bool rightarrow = false;
	char tempbikename[16];
	char leftarrowchar[2];
	char rightarrowchar[2];

	leftarrowchar[0] = 17;
	leftarrowchar[1] = 0;
	rightarrowchar[0] = 16;
	rightarrowchar[1] = 0;

	for ( i = 0; i < BikeList.items; i++ )
	{
		if ( i < num )
		{
			leftarrow = true;
		}

		if ( i > num )
		{
			rightarrow = true;
		}
	}

	copy_string( tempbikename, sizeof( tempbikename ), name );

	if ( leftarrow )
	{
		copy_string( tempbikename, sizeof( tempbikename ), leftarrowchar );
		append_string( tempbikename, sizeof( tempbikename ), name );
	}

	if ( rightarrow )
	{
		append_string( tempbikename, sizeof( tempbikename ), rightarrowchar );
	}

	copy_string( name, size, tempbikename );
}

void ExitBikeSelection( MENUITEM * /*item*/ )
{


	if( CameraStatus != CAMERA_AtStart )
		ShowHoloModel( HoloModelLookup[ BikeList.selected_item ] );

	SelectedBike = BikeList.selected_item;
	SelectedBikeFrame = BikeChars[ BikeList.selected_item ];
	SelectedBikeScale = BikeModelScale[ BikeList.selected_item ];
	Config.bike = SelectedBike;
	player_config->bike = Config.bike;
	write_config( player_config, biker_config );
	copy_string(bike_name, sizeof( bike_name ),(char*)BikeList.item[BikeList.selected_item]);
	AddBikeArrow( bike_name, sizeof( bike_name ), SelectedBike );
	copy_string(biker_text, sizeof( biker_text ),BikerText[BikeList.selected_item]);
	if ( WhoIAm != (u_int8_t) -1 )
	{
		Ships[ WhoIAm ].BikeNum = ( SelectedBike % MAXBIKETYPES );
	}
	UpdateSfxForBiker( SelectedBike );
}

void ExitBikeComputerSelection( MENUITEM * /*item*/ )
{
	static u_int32_t CurrentSpeechID = 0;

	player_config->bikecomp = BikeComputerList.selected_item;
	Config.bikecomp = player_config->bikecomp;	// backward compatability

	UpdateSfxForBikeComputer( player_config->bikecomp );

	if ( CurrentSpeechID ) StopSfx( CurrentSpeechID );
	CurrentSpeechID = PlaySfx( SFX_BIKECOMP_EX, 1.0F );

	if( MyGameStatus == STATUS_Title )
		MenuBack();
}

/*===================================================================
	Procedure	:		Menu Go full Screen....or window....
	Input		:		Nothing
	Output		:		Nothing
===================================================================*/
void MenuGoFullScreen( MENUITEM * /*Item*/ )
{
	if( MyGameStatus == STATUS_Title )
	{
		LastMenu = CurrentMenu;
		VduClear();
	}

	bIgnoreWM_SIZE = true;

	RenderModeSelect( render_info.CurrMode, !render_info.fullscreen, render_info.vsync );

	// user goes into window mode to do something else
	// so release their inputs and let them click to activate
	if ( ! render_info.fullscreen )
		input_grab( false );

	bIgnoreWM_SIZE = false;

	if( MyGameStatus == STATUS_Title )
	{
		FadeHoloLight(HoloLightBrightness);
		DarkenRoom2(RoomDarkness);
		ProcessVduItems( CurrentMenu );
		InitialTexturesSet = false;
	}
}



/*===================================================================
		Mode changing stuff..
===================================================================*/
void MakeModeList( MENU * /*Menu*/ )
{
	int i;
	ModeList.items = 0;
	ModeList.top_item = 0;

	if ((CameraStatus == CAMERA_AtLeftVDU) || (CameraStatus == CAMERA_AtRightVDU))
		ModeList.display_items = 16;
	else
		ModeList.display_items = 8;

	ModeList.selected_item = 0;

	for( i = 0; i < render_info.NumModes; i++ )
	{
		if( ModeList.items < MAXLISTITEMS )
		{
			WhichMode[ModeList.items] = i;
			if(i==0)
				snprintf( (char*)&ModeList.item[ModeList.items][0], sizeof( ModeList.item[ModeList.items] ), "default");
			else
				snprintf( (char*)&ModeList.item[ModeList.items][0], sizeof( ModeList.item[ModeList.items] ), "%d x %d" ,
					render_info.Mode[i].w , render_info.Mode[i].h );

			if( (render_info.Mode[i].w == render_info.ThisMode.w) &&
				(render_info.Mode[i].h == render_info.ThisMode.h))
			{
				ModeList.selected_item = ModeList.items;
			}

			ModeList.items++;
		}
	}

}

/*===================================================================
	Procedure	:		Menu Select a Mode...
	Input		:		Nothing
	Output		:		Nothing
===================================================================*/
void MenuSelectMode( MENU * /*Menu*/ )
{
	if ( render_info.CurrMode != WhichMode[ModeList.selected_item] )
		RenderModeSelect(WhichMode[ModeList.selected_item], render_info.fullscreen, render_info.vsync);
}

void NewMenuSelectMode( MENUITEM * /*Item*/ )
{
	int mode = WhichMode[ModeList.selected_item];

	LastMenu = CurrentMenu;
	VduClear();

	if ( render_info.fullscreen )
	{
		RenderModeSelect( mode, render_info.fullscreen, render_info.vsync );
	}
	else
	{
		bIgnoreWM_SIZE = true;
		RenderModeSelect( mode, render_info.fullscreen, render_info.vsync );
		bIgnoreWM_SIZE = false;

		// user goes into window mode to do something else
		// just let them click to regain inputs
		input_grab( false );
	}

	FadeHoloLight(HoloLightBrightness);
	DarkenRoom2(RoomDarkness);
	ProcessVduItems( CurrentMenu );

	InitialTexturesSet = false;
}

void InitDebugMenu( MENU * /*Menu*/ )
{
	InitRoomList();
	if ( RoomList.selected_item >= 0 && RoomList.selected_item < RoomList.items )
	{
		copy_string( RoomName.text, sizeof( RoomName.text ), (char*)RoomList.item[ RoomList.selected_item ] );
	}
}


void InitRoomList( void )
{
	int j;

	if ( Mloadheader.state )
	{
		RoomList.items = Mloadheader.num_groups;
		RoomList.selected_item = -1;
		for ( j = 0; j < RoomList.items; j++ )
		{
			copy_string( (char*)RoomList.item[ j ], sizeof( RoomList.item[ j ] ), Mloadheader.Group[ j ].name );
			if ( WhoIAm != (u_int8_t) -1 && Ships[WhoIAm].Object.Group == j )
				RoomList.selected_item = j;
		}
	}
	else
	{
		RoomList.items = 0;
		RoomList.selected_item = -1;
	}
}


void SetRoomName( MENUITEM * /*item*/ )
{
	if ( !strlen( RoomName.text ) )
		return; // abort if room name empty
	if ( GotoRoom( WhoIAm, RoomName.text ) )
	{
		RoomList.selected_item = Ships[WhoIAm].Object.Group;
		AddColourMessageToQue( MsgColours.SystemMessageColour, "You are now in %s", RoomName.text );
	}
	else
	{
		AddColourMessageToQue( MsgColours.SystemMessageColour, "Could not find %s", RoomName.text );
		AddColourMessageToQue( MsgColours.SystemMessageColour, "You are still in %s", Mloadheader.Group[ Ships[WhoIAm].Object.Group ].name );
	}
	MenuExit();
}


void ChooseRoom( MENUITEM * /*item*/ )
{
	if ( RoomList.selected_item < 0 || RoomList.selected_item >= Mloadheader.num_groups )
		return; // abort if invalid room
	if ( GotoRoom( WhoIAm, (char*)(char*)RoomList.item[ RoomList.selected_item ] ) )
	{
		copy_string( RoomName.text, sizeof( RoomName.text ), (char*)RoomList.item[ RoomList.selected_item ] );
		AddColourMessageToQue( MsgColours.SystemMessageColour, "You are now in %s", (char*)RoomList.item[ RoomList.selected_item ] );
	}
	else
	{
		AddColourMessageToQue( MsgColours.SystemMessageColour, "Could not find %s", (char*)RoomList.item[ RoomList.selected_item ] );
		AddColourMessageToQue( MsgColours.SystemMessageColour, "You are still in %s", Mloadheader.Group[ Ships[WhoIAm].Object.Group ].name );
	}
	MenuExit();
}

int8_t	DebuggingString[] = "Cheating";
int8_t	NotDebuggingString[] = "No Longer Cheating";

void DebugModeChanged( MENUITEM * /*item*/ )
{
	if( DebugViews.DebugInfo )
	{
		copy_string( (char*)&MacroText4.text[0], sizeof( MacroText4.text ), (char*)&DebuggingString[0] );
		SendGameMessage(MSG_TEXTMSG, 0, 0, TEXTMSGTYPE_Taunt1, 0);
		if( !CheatFlags.GodMode ) ToggleGodMode( nullptr );
	}
	else
	{
		copy_string( (char*)&MacroText4.text[0], sizeof( MacroText4.text ), (char*)&NotDebuggingString[0] );
		SendGameMessage(MSG_TEXTMSG, 0, 0, TEXTMSGTYPE_Taunt1, 0);
		if( CheatFlags.GodMode ) ToggleGodMode( nullptr );
	}
	InitInGameMenu( &MENU_InGame );
}

void SavePickups( MENUITEM * /*item*/ )
{
	SavePickupsPositions();
}

void ShowNodeToggle( MENUITEM * /*item*/ )
{
	ShowNodeNetwork( ( DebugViews.ShowNode ) ? 1 : 0 );
}

void ShowStartPointsToggle( MENUITEM * /*item*/ )
{
	if( DebugViews.ShowStartPoints )
	{
		DisplayStartPoints();
	}
	else
	{
		InitLines();
	}
}


/*===================================================================
	Procedure	:		Initialise Load Game Name list
	Input		:		Nothing
	Output		:		Nothing
===================================================================*/
void InitLoadSavedGameList( MENU * Menu )
{

	LoadSavedGameList.items = 0;

	if (CameraStatus != CAMERA_AtStart)	LoadSavedGameList.display_items = 10;
	else LoadSavedGameList.display_items = 8;

	LoadSavedGameList.item[0][0] = 0;
	while ( LoadSavedGameList.items < MAX_SAVEGAME_SLOTS )
	{
		char *gameinfo;

		gameinfo = SavedGameInfo( LoadSavedGameList.items );
		copy_string( (char*)LoadSavedGameList.item[ LoadSavedGameList.items ], sizeof( LoadSavedGameList.item[ 0 ] ), gameinfo );
		LoadSavedGameList.items++;
	}
	if ( LoadSavedGameList.selected_item < 0 || LoadSavedGameList.selected_item >= LoadSavedGameList.items )
		LoadSavedGameList.selected_item = 0;
	if ( Menu == &MENU_SaveGame )
	{
		int slot;

		for ( slot = 0; slot < LoadSavedGameList.items; slot++ )
		{
			if ( !SaveGameSlotUsed( ( LoadSavedGameList.selected_item + slot ) % LoadSavedGameList.items ) )
			{
				LoadSavedGameList.selected_item = ( LoadSavedGameList.selected_item + slot ) % LoadSavedGameList.items;
				break;
			}
		}
	}
	if ( LoadSavedGameList.selected_item < LoadSavedGameList.top_item )
	{
		if ( LoadSavedGameList.selected_item < LoadSavedGameList.display_items )
			LoadSavedGameList.top_item = 0;
		else
			LoadSavedGameList.top_item = LoadSavedGameList.selected_item;
	}
	else if ( LoadSavedGameList.selected_item >= LoadSavedGameList.top_item + LoadSavedGameList.display_items )
	{
		if ( LoadSavedGameList.selected_item + LoadSavedGameList.display_items > LoadSavedGameList.items )
			LoadSavedGameList.top_item = LoadSavedGameList.items - LoadSavedGameList.display_items + 1;
		else
			LoadSavedGameList.top_item = LoadSavedGameList.selected_item;
	}
}

void GoToStats( MENUITEM * /*Item*/ )
{
	CurrentMenu = nullptr;
	CurrentMenuItem = nullptr;
	MenuStackLevel = 0;
	NewLevelNum++;
	if( NewLevelNum >= LevelList.items )
		NewLevelNum = 0;
	LevelNum = -1;			// Force Level change
}

/*===================================================================
	Procedure	:	Level has been Changed...
	Input		:	MENU * Menu
	Output		:	nothing
===================================================================*/
void ExitLevelSelect( MENU * /*Menu*/ )
{
	CurrentMenu = nullptr;
	CurrentMenuItem = nullptr;
	MenuStackLevel = 0;
	NewLevelNum = LevelList.selected_item;

}

/*===================================================================
	Procedure	:		Get Game Prefs..
	Input		:		Nothing
	Output		:		Nothing
===================================================================*/
void GetGamePrefs( void )
{
	// default allow all pickups
	InitValidPickups();

	// ip / port

	config_get_strncpy( TCPAddress.text,		sizeof(TCPAddress.text),		"HostAddress",	"" );		// remote address
	config_get_strncpy( host_port_str.text,		sizeof(host_port_str.text),		"HostPort",		"2300" );	// remote port
	config_get_strncpy( local_port_str.text,	sizeof(local_port_str.text),	"LocalPort",	"2300" );	// local port

	// tracker

	config_get_strncpy( NetCfg.tracker_server, sizeof(NetCfg.tracker_server), "TrackerServer", "fly.thruhere.net" );
	NetCfg.tracker_port = config_get_int( "TrackerPort", 47624 );
	NetCfg.tracker_enabled = config_get_bool( "TrackerEnabled", true );

	// booleans

	VideoOpts.TintBikeTeamColor                = config_get_bool( "TintBikeTeamColor",		true );
	MyResetKillsPerLevel             = config_get_bool( "ResetKillsPerLevel",		false );
	VideoOpts.MyBrightShips                    = config_get_bool( "BrightShips",				false );
	MyRandomPickups                  = config_get_bool( "RandomPickups",			false );

	VideoOpts.MissileCameraEnable              = config_get_bool( "MissileCameraEnable",		true );
	RearCameraActive                 = config_get_bool( "RearCameraActive",			true );
	VideoOpts.BikeEnginesOn                    = config_get_bool( "BikeEnginesOn",			true );
	HudOpts.ShowWeaponsPossessedOnHUD		 = config_get_bool( "ShowWeaponsPossessedOnHUD", false );
	JoystickInput					 = config_get_bool( "JoystickInput", true );
	HudOpts.ShowClockOnHUD				     = config_get_bool( "ShowClockOnHUD", true );
	HudOpts.ShowKPMOnHUD				     = config_get_bool( "ShowKPMOnHUD", false );
	HudOpts.ShowSpeedOnHUD				     = config_get_bool( "ShowSpeedOnHUD", true );
	HudOpts.ShowPlayersOnHUD                 = config_get_bool( "ShowPlayersOnHUD",			true );
	HudOpts.ShowPlayersOnHUDbyKills          = config_get_bool( "ShowPlayersOnHUDbyKills",		true );
	HudOpts.ShowPlayerHealthAboveBikes       = config_get_bool( "ShowPlayerHealthAboveBikes", true );
	HudOpts.ShowPlayerHealthByScores         = config_get_bool( "ShowPlayerHealthByScores", true );
	HudOpts.ScaleFontPlayerHealthAboveBikes  = config_get_bool( "ScaleFontPlayerHealthAboveBikes", true );
	VideoOpts.BikeExhausts                     = config_get_bool( "BikeExhausts",				true );
	BountyBonus                      = config_get_bool( "BountyBonus",				true );
	MyUseShortPackets                = config_get_bool( "UseShortPackets",			true );
	HudOpts.ShowTeamInfo                     = config_get_bool( "ShowTeamInfo",				true );
	render_info.fullscreen			 = config_get_bool( "FullScreen",				false );

	memset( MyPickupValid, 0, sizeof(MyPickupValid) );

	MyPickupValid[ PICKUP_Mugs ]              = config_get_bool( "AllowMugs",             true );
	MyPickupValid[ PICKUP_HeatseakerPickup ]  = config_get_bool( "AllowHeatseaker",       true );
	MyPickupValid[ PICKUP_Scatter ]           = config_get_bool( "AllowScatter",          true );
	MyPickupValid[ PICKUP_Gravgon ]           = config_get_bool( "AllowGravgon",          true );
	MyPickupValid[ PICKUP_Launcher ]          = config_get_bool( "AllowLauncher",         true );
	MyPickupValid[ PICKUP_TitanStar ]         = config_get_bool( "AllowTitanStar",        true );
	MyPickupValid[ PICKUP_PurgePickup ]       = config_get_bool( "AllowPurgePickup",      true );
	MyPickupValid[ PICKUP_QuantumPickup ]     = config_get_bool( "AllowQuantumPickup",    true );
	MyPickupValid[ PICKUP_Trojax ]            = config_get_bool( "AllowTrojax",           true );
	MyPickupValid[ PICKUP_Pyrolite ]          = config_get_bool( "AllowPyrolite",         true );
	MyPickupValid[ PICKUP_SussGun ]           = config_get_bool( "AllowSussGun",          true );
	MyPickupValid[ PICKUP_Laser ]             = config_get_bool( "AllowLaser",            true );
	MyPickupValid[ PICKUP_Nitro ]             = config_get_bool( "AllowNitro",            true );
	MyPickupValid[ PICKUP_Orb ]               = config_get_bool( "AllowOrb",              true );
	MyPickupValid[ PICKUP_GoldenPowerPod ]    = config_get_bool( "AllowGoldenPowerPod",   true );

	MyPickupValid[ PICKUP_SpiderPod ]         = config_get_bool( "AllowSpiderPod",        false );
	MyPickupValid[ PICKUP_PinePickup ]        = config_get_bool( "AllowPinePickup",       false );
	MyPickupValid[ PICKUP_Thief ]             = config_get_bool( "AllowThief",            false );
	MyPickupValid[ PICKUP_Transpulse ]        = config_get_bool( "AllowTranspulse",       false );
	MyPickupValid[ PICKUP_Mantle ]            = config_get_bool( "AllowMantle",           false );
	MyPickupValid[ PICKUP_Inv ]               = config_get_bool( "AllowInv",              false );

	memmove( PickupValid, MyPickupValid, sizeof(PickupValid) );//memcpy

	// integers

	WaterDetailSlider.value          = config_get_int( "water",						WaterDetailSlider.max );
	CLAMP( WaterDetailSlider.value, WaterDetailSlider.max );
	SetWaterDetail( &WaterDetailSlider );

	TextScaleSlider.value = config_get_int("TextScale", 0.0F);
	CLAMP(TextScaleSlider.value, TextScaleSlider.max);
	SetTextScale( &TextScaleSlider );

	SfxSlider.value                  = config_get_int( "SfxVolume",					(int)(SfxSlider.max				* 1.00F) );
	MusicSlider.value                = config_get_int( "MusicVolume",				(int)(MusicSlider.max			* 0.60F) );
	FlagSfxSlider.value              = config_get_int( "FlagSfxVolume",				(int)(FlagSfxSlider.max			* 0.80F) );
	BikerSpeechSlider.value          = config_get_int( "BikerSpeechVolume",			(int)(BikerSpeechSlider.max		* 1.00F) );
	BikeCompSpeechSlider.value       = config_get_int( "BikeCompSpeechVol",			(int)(BikeCompSpeechSlider.max	* 1.00F) );

	CLAMP( SfxSlider.value,				SfxSlider.max );
	CLAMP( MusicSlider.value,			MusicSlider.max );
	music_set_volume( (float)MusicSlider.value / (float)MusicSlider.max );
	CLAMP( FlagSfxSlider.value,			FlagSfxSlider.max );
	CLAMP( BikerSpeechSlider.value,		BikerSpeechSlider.max );
	CLAMP( BikeCompSpeechSlider.value,	BikeCompSpeechSlider.max );

	GammaSlider.value                = config_get_int( "Gamma",						(int)(GammaSlider.max * 0.65F) );

	DebugPrintf("gamma read from config as %d, max %d\n",GammaSlider.value,GammaSlider.max);
	CLAMP( GammaSlider.value, GammaSlider.max );
	DebugPrintf("gamma after clamp: %d\n",GammaSlider.value);
	Gamma = ((float)GammaSlider.value / 100.0F);
	DebugPrintf("gamma variable: %d/100.0F = %f\n",GammaSlider.value,Gamma);

	MaxKillsSlider.value             = config_get_int( "MaxKills",					0 );
	MyTimeLimit.value                = config_get_int( "TimeLimit",					0);
	CTFSlider.value                  = config_get_int( "CTFrules",					CTF_STANDARD );
	GoalScoreSlider.value            = config_get_int( "FlagScore",					5 );
	BountyBonusSlider.value          = config_get_int( "BountyInterval",			10 );
	MyPacketsSlider.value            = config_get_int( "PacketsPerSecond",			10 );

	CLAMP( MaxKillsSlider.value,		MaxKillsSlider.max );
	CLAMP( MyTimeLimit.value,			MyTimeLimit.max );
	CLAMP( CTFSlider.value,				CTFSlider.max );
	CLAMP( GoalScoreSlider.value,		GoalScoreSlider.max );
	CLAMP( BountyBonusSlider.value,		BountyBonusSlider.max );
	CLAMP( MyPacketsSlider.value,		MyPacketsSlider.max );

	NumPrimaryPickupsSlider.value    = config_get_int( "NumPrimaryPickups",			1 );
	CLAMP( NumPrimaryPickupsSlider.value, NumPrimaryPickupsSlider.max );
	NumPrimaryPickups = NumPrimaryPickupsSlider.value;

	render_info.default_mode.w  = config_get_int( "ScreenWidth", 0 );
	render_info.default_mode.h  = config_get_int( "ScreenHeight", 0 );
	render_info.vsync  = config_get_int( "VSync", 0 );

	MatureContent										 = config_get_int( "MatureContent", 2);
	MsgColours.HUDColour												 = config_get_int( "HUDColour", YELLOW );
	InGameMenuColour								 = config_get_int( "InGameMenuColour", YELLOW );
	MsgColours.MilestoneMessagesColour          = config_get_int( "MilestoneMessagesColour",	RED );
	MsgColours.KillMessageColour                = config_get_int( "KillMessageColour",			GREEN );
	MsgColours.SystemMessageColour              = config_get_int( "SystemMessageColour",		YELLOW );
	MsgColours.FlagMessageColour                = config_get_int( "FlagMessageColour",			BLUE );
	MsgColours.PlayerMessageColour              = config_get_int( "PlayerMessageColour",		WHITE );
	MsgColours.PickupMessageColour              = config_get_int( "PickupMessageColour",		GREEN );
	MsgColours.TauntMessageColour               = config_get_int( "TauntMessageColour",		GREEN );
	MsgColours.MyMessageColour                  = config_get_int( "MyMessageColour",			  WHITE );
	MsgColours.MaxMessageTime                   = config_get_float( "MaxMessageTime",    5.0f );

	CLAMP( InGameMenuColour, MAXFONTCOLOURS );
	CLAMP( MsgColours.MilestoneMessagesColour,	MAXFONTCOLOURS );
	CLAMP( MsgColours.KillMessageColour,		MAXFONTCOLOURS );
	CLAMP( MsgColours.SystemMessageColour,		MAXFONTCOLOURS );
	CLAMP( MsgColours.FlagMessageColour,		MAXFONTCOLOURS );
	CLAMP( MsgColours.PlayerMessageColour,		MAXFONTCOLOURS );
	CLAMP( MsgColours.PickupMessageColour,		MAXFONTCOLOURS );
	CLAMP( MsgColours.TauntMessageColour,		MAXFONTCOLOURS );
	CLAMP( MsgColours.MyMessageColour,			MAXFONTCOLOURS );

	MyColPerspective                   = config_get_int( "ColPerspective",			COLPERS_Descent );
	CLAMP( MyColPerspective, 1 );

	GameType                         = config_get_int( "GameType",					GAME_Normal );
	CLAMP( GameType, MAX_GAMETYPE );

#ifdef __3DS__
	VideoOpts.g_object_shine      = config_get_bool( "ObjectShine",     true );
	VideoOpts.g_wall_detail       = config_get_bool( "WallDetail",      true );
	VideoOpts.g_stereo_invert     = config_get_bool( "Invert3D",        false );
	/* The 3D style and depth (issue #6). StereoDeep stores the Deep choice, so
	 * a config written before this existed, or one with the keys missing, gets
	 * Deep at full depth — the picture the player already had. The values are
	 * clamped on the way in because the file is editable on the SD card, and
	 * both sliders are re-seeded from them so the menu shows what the game
	 * will actually use rather than what the last session left in the struct. */
	{
		bool stereo_deep = config_get_bool( "StereoDeep", STEREO_DEEP_DEFAULT );
		int stereo_depth = stereo_depth_clamp( config_get_int( "StereoDepth", STEREO_DEPTH_DEFAULT ) );
		VideoOpts.g_stereo_classic = !stereo_deep;
		VideoOpts.g_stereo_depth   = stereo_depth;
		StereoStyleSlider.value = stereo_deep ? 1 : 0;
		StereoStyleSlider.oldvalue = StereoStyleSlider.value;
		StereoDepthSlider.value = stereo_depth;
		StereoDepthSlider.oldvalue = stereo_depth;
	}

	/* 800px Mode (issue #8), default off. Read through the hardware check rather
	 * than around it: an Old 2DS gets false whatever configs/main.txt says, so a
	 * config copied off a console that can do wide mode cannot put this one into
	 * a mode it does not have, and hide_unsupported_wide800_rows() below then takes
	 * the row out of the menus so the player is never offered a mode this console
	 * cannot do. */
	VideoOpts.g_wide_800 = platform_wide_mode_supported() && config_get_bool( "Wide800", false );

	/* 2x antialiasing, default off. Nothing gates it on hardware and nothing forces
	 * it down: the display-transfer downscale it asks for is available on every 3DS
	 * model, the original Old 2DS included, so the row is always offered and a loaded
	 * value always stands. A console whose VRAM cannot hold the doubled top-screen
	 * targets runs at 1x anyway — the renderer falls back and logs it. */
	VideoOpts.g_antialias = config_get_bool( "Antialias", false );

	/* With the setting resolved, drop the row from both Visual Settings menus on a
	 * console that cannot do wide mode. GetGamePrefs runs once at start-up before any
	 * menu is drawn, so this is a safe pre-menu point to edit the menu tables. */
	hide_unsupported_wide800_rows();
#endif

	// Stereo options
	render_info.stereo_enabled = config_get_bool( "StereoEnabled", false );
	render_info.stereo_mode = (stereo_mode_t)config_get_float( "StereoMode", STEREO_MODE_COLOR );
	render_info.stereo_eye_sep = config_get_float( "StereoEyeSep", 20 );
	render_info.stereo_focal_dist = config_get_float( "StereoFocalDist", 750 );
	render_info.stereo_right_color = (stereo_right_color_t)config_get_float( "StereoRightColor", ST_CYAN );

	// initialize sliders to above values
	StereoColorSlider.value = render_info.stereo_right_color;
	StereoModeSlider.value = render_info.stereo_mode;

	// use original textures if requested and textures/original folder exists
	VideoOpts.use_original_textures = config_get_bool( "UseOriginalTextures", false );
}

/*===================================================================
	Procedure	:		Set last game played info from the registry..
	Input		:		Nothing
	Output		:		Nothing
===================================================================*/
void SetGamePrefs( void )
{
	// ip / port

	config_set_str( "HostAddress",	TCPAddress.text );	// remote address
	config_set_str( "HostPort",	host_port_str.text );	// remote port
	config_set_str( "LocalPort",	local_port_str.text );	// local

	// tracker

	config_set_str( "TrackerServer",		NetCfg.tracker_server );
	config_set_int( "TrackerPort",			NetCfg.tracker_port );
	config_set_bool( "TrackerEnabled",		NetCfg.tracker_enabled );

	// booleans

	config_set_bool( "TintBikeTeamColor",     VideoOpts.TintBikeTeamColor );
	config_set_bool( "ResetKillsPerLevel",		MyResetKillsPerLevel );
	config_set_bool( "BrightShips",			VideoOpts.MyBrightShips );
	config_set_bool( "MissileCameraEnable",		VideoOpts.MissileCameraEnable );
	config_set_bool( "RearCameraActive",		RearCameraActive );
	config_set_bool( "BikeEnginesOn",		VideoOpts.BikeEnginesOn );
	config_set_bool( "ShowWeaponsPossessedOnHUD", HudOpts.ShowWeaponsPossessedOnHUD );
	config_set_bool( "JoystickInput", JoystickInput );
	config_set_bool( "ShowClockOnHUD", HudOpts.ShowClockOnHUD );
	config_set_bool( "ShowKPMOnHUD", HudOpts.ShowKPMOnHUD );
	config_set_bool( "ShowSpeedOnHUD", HudOpts.ShowSpeedOnHUD );
	config_set_bool( "ShowPlayersOnHUD",		HudOpts.ShowPlayersOnHUD );
	config_set_bool( "ShowPlayersOnHUDbyKills",	HudOpts.ShowPlayersOnHUDbyKills );
	config_set_bool( "ShowPlayerHealthAboveBikes", HudOpts.ShowPlayerHealthAboveBikes );
	config_set_bool( "ShowPlayerHealthByScores", HudOpts.ShowPlayerHealthByScores );
	config_set_bool( "ScaleFontPlayerHealthAboveBikes", HudOpts.ScaleFontPlayerHealthAboveBikes );
	config_set_bool( "BikeExhausts",		VideoOpts.BikeExhausts );
	config_set_bool( "BountyBonus",			BountyBonus );
	config_set_bool( "RandomPickups",		MyRandomPickups );
	config_set_bool( "UseShortPackets",		MyUseShortPackets );
	config_set_bool( "ShowTeamInfo",		HudOpts.ShowTeamInfo );
	config_set_bool( "FullScreen",			render_info.fullscreen );

	config_set_bool( "AllowMugs",               MyPickupValid[ PICKUP_Mugs ] );
	config_set_bool( "AllowHeatseaker",         MyPickupValid[ PICKUP_HeatseakerPickup ] );
	config_set_bool( "AllowScatter",            MyPickupValid[ PICKUP_Scatter ] );
	config_set_bool( "AllowGravgon",            MyPickupValid[ PICKUP_Gravgon ] );
	config_set_bool( "AllowLauncher",           MyPickupValid[ PICKUP_Launcher ] );
	config_set_bool( "AllowTitanStar",          MyPickupValid[ PICKUP_TitanStar ] );
	config_set_bool( "AllowPurgePickup",        MyPickupValid[ PICKUP_PurgePickup ] );
	config_set_bool( "AllowQuantumPickup",      MyPickupValid[ PICKUP_QuantumPickup ] );
	config_set_bool( "AllowTrojax",             MyPickupValid[ PICKUP_Trojax ] );
	config_set_bool( "AllowPyrolite",           MyPickupValid[ PICKUP_Pyrolite ] );
	config_set_bool( "AllowSussGun",            MyPickupValid[ PICKUP_SussGun ] );
	config_set_bool( "AllowLaser",              MyPickupValid[ PICKUP_Laser ] );
	config_set_bool( "AllowNitro",              MyPickupValid[ PICKUP_Nitro ] );
	config_set_bool( "AllowOrb",                MyPickupValid[ PICKUP_Orb ] );
	config_set_bool( "AllowGoldenPowerPod",     MyPickupValid[ PICKUP_GoldenPowerPod ] );
	config_set_bool( "AllowSpiderPod",          MyPickupValid[ PICKUP_SpiderPod ] );
	config_set_bool( "AllowPinePickup",         MyPickupValid[ PICKUP_PinePickup ] );
	config_set_bool( "AllowThief",              MyPickupValid[ PICKUP_Thief ] );
	config_set_bool( "AllowTranspulse",         MyPickupValid[ PICKUP_Transpulse ] );
	config_set_bool( "AllowMantle",             MyPickupValid[ PICKUP_Mantle ] );
	config_set_bool( "AllowInv",                MyPickupValid[ PICKUP_Inv ] );
	config_set_bool( "VSync",                   render_info.vsync );

	// integers

	config_set_int( "ScreenWidth",			render_info.Mode[ render_info.CurrMode ].w );
	config_set_int( "ScreenHeight",			render_info.Mode[ render_info.CurrMode ].h );
	config_set_int( "SfxVolume",			SfxSlider.value );
	config_set_int( "MusicVolume",		MusicSlider.value );
	config_set_int( "FlagSfxVolume",		FlagSfxSlider.value );
	config_set_int( "Gamma",			GammaSlider.value );
	config_set_int( "water",			WaterDetailSlider.value );
	config_set_int( "TextScale", TextScaleSlider.value );
	config_set_int( "TimeLimit",			MyTimeLimit.value );
	config_set_int( "HUDColour", MsgColours.HUDColour );
	config_set_int( "InGameMenuColour", InGameMenuColour );
	config_set_int( "KillMessageColour",		MsgColours.KillMessageColour );
	config_set_int( "MilestoneMessagesColour",	MsgColours.MilestoneMessagesColour );
	config_set_int( "SystemMessageColour",		MsgColours.SystemMessageColour );
	config_set_int( "FlagMessageColour",		MsgColours.FlagMessageColour );
	config_set_int( "PlayerMessageColour",		MsgColours.PlayerMessageColour );
	config_set_int( "PickupMessageColour",		MsgColours.PickupMessageColour );
	config_set_int( "TauntMessageColour",		MsgColours.TauntMessageColour );
	config_set_int( "MyMessageColour",		MsgColours.MyMessageColour );
	config_set_int( "ColPerspective",		MyColPerspective );
	config_set_int( "MaxKills",			MaxKillsSlider.value );
	config_set_int( "GameType",			GameType );
	config_set_int( "CTFrules",			CTFSlider.value );
	config_set_int( "NumPrimaryPickups",		NumPrimaryPickupsSlider.value );
	config_set_int( "PacketsPerSecond",		MyPacketsSlider.value );
	config_set_int( "BountyInterval",		BountyBonusSlider.value );
	config_set_int( "BikerSpeechVolume",		BikerSpeechSlider.value );
	config_set_int( "BikeCompSpeechVol",		BikeCompSpeechSlider.value );
	config_set_int( "MatureContent", MatureContent	);

	config_set_int( "FlagScore",			GoalScoreSlider.value );

	// floats
	config_set_float( "MaxMessageTime",	MsgColours.MaxMessageTime );

	// Stereo options
	config_set_bool( "StereoEnabled",		render_info.stereo_enabled );
	config_set_float( "StereoMode",		render_info.stereo_mode );
	config_set_float( "StereoEyeSep",		render_info.stereo_eye_sep );
	config_set_float( "StereoFocalDist",		render_info.stereo_focal_dist );
	config_set_float( "StereoRightColor",		render_info.stereo_right_color );

#ifdef __3DS__
	config_set_bool( "ObjectShine",     VideoOpts.g_object_shine );
	config_set_bool( "WallDetail",      VideoOpts.g_wall_detail );
	config_set_bool( "Invert3D",        VideoOpts.g_stereo_invert );
	/* Sync from the sliders before writing: the menu rows drive the sliders and
	 * the sliders drive VideoOpts, and a menu can be left with B rather than
	 * through a slider commit. StereoDepth is written clamped so a bad value
	 * that was loaded is corrected on the next save. The existing StereoEyeSep /
	 * StereoFocalDist lines are untouched — StereoFocalDist stays the base
	 * focal distance the styles scale, never a style's effective value. */
	VideoOpts.g_stereo_classic = ( StereoStyleSlider.value == 0 );
	VideoOpts.g_stereo_depth   = stereo_depth_clamp( StereoDepthSlider.value );
	config_set_bool( "StereoDeep",        !VideoOpts.g_stereo_classic );
	config_set_int(  "StereoDepth",       VideoOpts.g_stereo_depth );

	/* 800px Mode (issue #8). The row is hidden on an Old 2DS so it cannot be toggled
	 * there, but the value is still written through the hardware check and the
	 * in-memory copy forced down with it, so a config copied in cannot leave Wide800
	 * true in the file for the next boot to find. */
	VideoOpts.g_wide_800 = platform_wide_mode_supported() && VideoOpts.g_wide_800;
	config_set_bool( "Wide800",           VideoOpts.g_wide_800 );

	/* 2x antialiasing, written as the player left it — no hardware check, because
	 * there is no model that cannot do it (see GetGamePrefs). */
	config_set_bool( "Antialias",         VideoOpts.g_antialias );
#endif

	config_save();
}

bool CompareVectors(VECTOR vector1, VECTOR vector2)
{
	if ((vector1.x == vector2.x) && (vector1.y == vector2.y) && (vector1.z == vector2.z))
		return true;
	else
		return false;
}

void SetTextures (MENU *menu)
{
	int i;

	i = 0;

	while (menu->Item[i].x != -1)
	{	if (i>5)
			Msg("Too many textures to set");	// There should only ever be 6 textures set
		CurrentTextures[i] = menu->Item[i].FrameNo;
		i++;
	}
}

void SetDiscStatus(MENU *menu)
{
	DiscStatus = menu->MenuStatus;
}

/*===================================================================
	Procedure	:		sets each vertex intensity of a model to a given fraction of the original
	Input		:		Model num, fraction of orig, intensity, ptr to Exclude - list of vertices
						that are to be left unchanged.
	Output		:		nothing

	Note		:		Only allows vertices to be excluded from one group & exec buffer at present.
===================================================================*/
bool TintModelVertices( u_int16_t Model, float percent, EXCLUDEDVERTICES *Exclude )
{
	LVERTEX			*DstVerts = nullptr;
	u_int16_t					Group;
	u_int16_t					Vert;
	u_int16_t					Mesh;
	MXLOADHEADER	*		DstMloadheader;
	LVERTEX			*VertPtr;
	COLOR				Colour;
	u_int8_t red, green, blue, alpha;
	int i;
	int *CurrentExclude;
	int NumberToExclude;
	int ExcludedSoFar = 0;

	DstMloadheader = &ModelHeaders[ Model ];

	for( Group = 0; Group < DstMloadheader->num_groups; Group++ )
	{
		for( Mesh = 0; Mesh < DstMloadheader->Group[ Group ].num_meshes; Mesh++ )
		{
			if ((Exclude) && (Exclude->Mesh == Mesh) && (Exclude->Group == Group))
			{	CurrentExclude = Exclude->VertexPtr;
				NumberToExclude = Exclude->NumVertices;
				ExcludedSoFar = 0;
			}
			else
			{
				CurrentExclude = nullptr;
				NumberToExclude = 0;
			}
			if (NumberToExclude == EXCLUDE_ALL)
				continue;


			if (!(FSLockVertexBuffer(&DstMloadheader->Group[ Group ].renderObject[Mesh], &DstVerts)))
			{
				return false;
			}

			Vert = DstMloadheader->Group[ Group ].num_verts_per_mesh[ Mesh ];

			VertPtr = DstMloadheader->Group[Group].originalVerts[Mesh];

			for (i=0; i<Vert; i++)
			{
				red = (u_int8_t)RGBA_GETRED(VertPtr->color);
				green = (u_int8_t)RGBA_GETGREEN(VertPtr->color);
				blue = (u_int8_t)RGBA_GETBLUE(VertPtr->color);
				alpha = (u_int8_t)RGBA_GETALPHA(VertPtr->color);

				if ((CurrentExclude) && (*CurrentExclude == i))
				{
					ExcludedSoFar++;
					if (ExcludedSoFar == NumberToExclude)
						CurrentExclude = nullptr;
					else
						CurrentExclude++;
				}
				else
				{
					red = (u_int8_t)((float)red * percent);
					green = (u_int8_t)((float)green * percent);
					blue = (u_int8_t)((float)blue * percent);
				}

				Colour = RGBA_MAKE( red, green, blue, alpha );
				if( !Colour )
					return false;

				DstVerts->color = Colour;
				DstVerts++;

				VertPtr++;
			}

			if (!(FSUnlockVertexBuffer(&DstMloadheader->Group[ Group ].renderObject[Mesh])))
			{
				return false;
			}
		}
	}
	return true;
}

void GetExtremeOffsets( u_int16_t Model, PLANE * /*plane*/, float *minoffset, float *maxoffset )
{
	u_int16_t					Group;
	u_int16_t					Mesh;
	MXALOADHEADER	*		ModelHeaderPtr;
	MXLOADHEADER	*		MxModelHeaderPtr;
	int i, TotalVerts;
	LVERTEX			*VertPtr;
	VECTOR tempvert;
	float dist;


	if ( TitleModelSet[ Model ].DoIMorph )
	{
		ModelHeaderPtr = &MxaModelHeaders[ Models[Model].ModelNum];

		*minoffset = 0.0F;
		*maxoffset = 0.0F;

		for( Group = 0; Group < ModelHeaderPtr->num_groups; Group++ )
		{
			for( Mesh = 0; Mesh < ModelHeaderPtr->Group[ Group ].num_meshes; Mesh++ )
			{
				TotalVerts = ModelHeaderPtr->Group[ Group ].num_verts_per_mesh[ Mesh ];
				VertPtr = ModelHeaderPtr->Group[Group].originalVerts[Mesh];

				for (i=8; i<TotalVerts; i++)	//ignore bounding box, so start at 8...
				{
					tempvert.x = VertPtr[i].x * Models[Model].Xscale;
					tempvert.y = VertPtr[i].y * Models[Model].Yscale;
					tempvert.z = VertPtr[i].z * Models[Model].Zscale;

					dist = tempvert.z;	// assumes z plane!!!

					if (dist > *maxoffset)
						*maxoffset = dist;

					if (dist < *minoffset)
						*minoffset = dist;
				}
			}
		}
	}else
	{
		MxModelHeaderPtr = &ModelHeaders[ Models[Model].ModelNum];

		*minoffset = 0.0F;
		*maxoffset = 0.0F;

		for( Group = 0; Group < MxModelHeaderPtr->num_groups; Group++ )
		{
			for( Mesh = 0; Mesh < MxModelHeaderPtr->Group[ Group ].num_meshes; Mesh++ )
			{
				TotalVerts = MxModelHeaderPtr->Group[ Group ].num_verts_per_mesh[ Mesh ];
				VertPtr = MxModelHeaderPtr->Group[Group].originalVerts[Mesh];

				for (i=8; i<TotalVerts; i++)	//ignore bounding box, so start at 8...
				{
					tempvert.x = VertPtr[i].x * Models[Model].Xscale;
					tempvert.y = VertPtr[i].y * Models[Model].Yscale;
					tempvert.z = VertPtr[i].z * Models[Model].Zscale;

					dist = tempvert.z;

					if (dist > *maxoffset)
						*maxoffset = dist;

					if (dist < *minoffset)
						*minoffset = dist;
				}
			}
		}
	}
}

bool TintOneVertex( u_int16_t Model, u_int16_t Group, u_int16_t Mesh, int VertexNo, float tr, float tg, float tb, float ta )
{
	LVERTEX			*DstVerts = nullptr;
	MXLOADHEADER	*		DstMloadheader;
	LVERTEX			*VertPtr;
	COLOR				Colour;
	u_int8_t red, green, blue, alpha;
	u_int8_t vred, vgreen, vblue, valpha;

	DstMloadheader = &ModelHeaders[ Model ];

	if (!(FSLockVertexBuffer(&DstMloadheader->Group[ Group ].renderObject[Mesh], &DstVerts)))
	{
		return false;
	}

	VertPtr = &(DstMloadheader->Group[Group].originalVerts[Mesh])[VertexNo];

	vred = (u_int8_t)RGBA_GETRED(VertPtr->color);
	vgreen = (u_int8_t)RGBA_GETGREEN(VertPtr->color);
	vblue = (u_int8_t)RGBA_GETBLUE(VertPtr->color);
	valpha = (u_int8_t)RGBA_GETALPHA(VertPtr->color);

	red = (u_int8_t)((float)vred * tr);
	green = (u_int8_t)((float)vgreen * tg);
	blue = (u_int8_t)((float)vblue * tb);
	alpha = (u_int8_t)((float)valpha * ta);

	Colour = RGBA_MAKE( red, green, blue, alpha );
	if( !Colour )
		return false;

	DstVerts[VertexNo].color = Colour;

	if (!(FSUnlockVertexBuffer(&DstMloadheader->Group[ Group ].renderObject[Mesh])))
	{
		return false;
	}

	return true;
}

/*===================================================================
	Procedure	:		increases the texture frame no. of a disc by one
	Input		:		disc number
	Output		:		nothing
===================================================================*/
void HighlightDisc(int disc)
{
	/* The disc index comes from a menu item's y, which for the flat VDU
	 * menus is a screen coordinate and not a disc at all. Without this guard
	 * a bad index reads a pointer past the end of PolyAnim[] and the write
	 * below lands on unmapped memory. */
	if (disc < 0 || disc >= TITLE_DISCS)
		return;

	if( PolyAnim[disc] )
		PolyAnim[disc]->newframe = CurrentTextures[disc] + 1;

}

/*===================================================================
	Procedure	:		restores original texture frame of disc
	Input		:		disc number
	Output		:		nothing
===================================================================*/
void ResetDisc(int disc)
{
	/* Same guard as HighlightDisc: this one had neither a range check nor a
	 * null check, so an out-of-range disc wrote through a garbage pointer. */
	if (disc < 0 || disc >= TITLE_DISCS)
		return;

	if( PolyAnim[disc] )
		PolyAnim[disc]->newframe = CurrentTextures[disc];
}

/*===================================================================
	Procedure	:		initialises rotation sequence for difficulty level disc
	Input		:		menu item (not used)
	Output		:		nothing
===================================================================*/

void DifficultySet (MENUITEM * /*item*/)
{

	MenuState = MENUSTATE_DifficultySet;
}

void InitDifficultyLevel ( MENU *Menu )
{
	MENUITEM *Item;
	static int DifficultyLookup[ 4 ] = { 4, 6, 8, 10 };

	for ( Item = Menu->Item; Item->x >= 0 ; Item++ )
	{
		if ( Item->y == TITLE_MODEL_Disc3 )
		{
			Item->FrameNo = DifficultyLookup[ DifficultyLevel ];
			break;
		}
	}
}

TEXTINFO *InitTextInfo( void )
{
	TEXTINFO *TextInfo;

	TextInfo = (TEXTINFO*)malloc ( sizeof (TEXTINFO) );
	memset( TextInfo, 0, sizeof(TEXTINFO) );

	if (!TextInfo)
	{	Msg("Title.c   InitTextInfo:  unable to allocate memory\n");
		exit(1);
	}

	TextInfo->text = nullptr;						// text string
	TextInfo->highlight = false;					// item highlighted?
	TextInfo->highlighttype = HighlightType::Pulsing;
	TextInfo->xmin = 0;						//
	TextInfo->ymin = 0;						// bounding box for text
	TextInfo->xmax = 0;						// (VDU co-ordinates)
	TextInfo->ymax = 0;						//
	TextInfo->font = FONT_Small;						// font size (small, medium, large)
	TextInfo->flags = 0;						// formatting info
	TextInfo->num_lines = 0;					// number of lines once formatted
	TextInfo->boxdone = false;
	TextInfo->num_pointers_to_free = 0;
	TextInfo->force_fit = false;

	return TextInfo;
}

void AddToFlatMenuList( MENUITEM *Item )
{
	LIST *l;
	TEXTINFO *TextInfo;
	int i, current;

	l = (LIST *)(Item->Variable);

	for (i=0; i < Item->numtextitems; i++)
	{

		TextInfo = Item->TextInfo[i];

		if(!TextInfo)
			continue;

		current = l->top_item + i;

		if (current >= l->items)
		{
			if (TextInfo->text != (u_int8_t*)EmptyString)
			{
				TextInfo->text = (u_int8_t*)EmptyString;
				PrintTextItem(TextInfo);
			}
		}
		else
		{
			if (!TextInfo->text)
			{
				copy_string( (char*)l->old_item[current], sizeof(l->item[0]), (char*)l->item[current] );
				TextInfo->text = l->old_item[current];
				PrintTextItem(TextInfo);
			}else
			{
				if (strcmp( (char*)TextInfo->text, (char*)l->item[current] ) != 0)		// if text has changed
				{
					copy_string( (char*)l->old_item[current], sizeof(l->item[0]), (char*)l->item[current] );

					TextInfo->text = l->old_item[current];
					PrintTextItem(TextInfo);
				}
			}
		}

		if (current == l->selected_item)
			TextInfo->highlight = true;
		else
			TextInfo->highlight = false;

		if (!(CurrentMenuItem->highlightflags & TEXTFLAG_ManualListHighlight))
		{
			if (CurrentMenuItem == Item)
				TextInfo->highlighttype = HighlightType::Pulsing;
			else
				TextInfo->highlighttype = HighlightType::Static;
		}
	}
}

void AddToTextStack( TEXTINFO *TextInfo )
{
	int i;

	if(!TextInfo)return;

	for ( i = 0; i < TextStackLevel; i++ )
	{
		if ( !TextStack[ i ] )
		{
			TextStack[ i ] = TextInfo;
			return;
		}
	}

	if( TextStackLevel + 1 < MAXTEXTITEMS )
		TextStack[ TextStackLevel++ ] = TextInfo;
}

void DrawFlatMenuList( MENUITEM *Item )
{
	LIST *l;
	TEXTINFO *TextInfo;
	int i;

	l = (LIST *)(Item->Variable);
	l->old_top_item = l->top_item;
	l->old_selected_item = l->selected_item;
	l->Static = false;

	Item->numtextitems = 0;

	for (i=0; i < l->display_items; i++)
	{

		copy_string( (char*)l->old_item[i], sizeof(l->item[0]), EmptyString );

		Item->TextInfo[i] = InitTextInfo();

		Item->numtextitems++;

		//write relevent info into structure
		TextInfo = Item->TextInfo[i];

		TextInfo->xmin = Item->x;
		TextInfo->ymin = (((Item->ymax - Item->y)/l->display_items) * i) + Item->y;
		TextInfo->xmax = Item->xmax;
		TextInfo->ymax = (((Item->ymax - Item->y)/l->display_items) * (i + 1)) + Item->y;
		TextInfo->font = Item->font;
		TextInfo->flags = Item->highlightflags;

		AddToTextStack( TextInfo );

	}

	AddToFlatMenuList( Item );
}

void DrawSplitMenuList( MENUITEM *Item )
{
	LIST *l;
	TEXTINFO *TextInfo;
	int i, column;
	int border, width, newxmax, newxmin, columnoffset;

	l = (LIST *)(Item->Variable);
	l->old_top_item = l->top_item;
	l->old_selected_item = l->selected_item;

	border = Item->x;
	width = Item->xmax - Item->x;
	newxmax = VDU_Width - border;
	newxmin = newxmax - width;
	columnoffset = newxmin - Item->x;

	for (column = 0; column < 2; column++)
	{
		for (i=0; i < l->display_items / 2; i++)
		{

			copy_string( (char*)l->old_item[i + column * (l->display_items / 2)], sizeof(l->item[0]), EmptyString );

			Item->TextInfo[i + column * (l->display_items / 2)] = InitTextInfo();

			Item->numtextitems++;

			//write relevent info into structure
			TextInfo = Item->TextInfo[i + column * (l->display_items / 2)];

			TextInfo->xmin = Item->x + column * columnoffset;
			TextInfo->ymin = (((Item->ymax - Item->y)/l->display_items) * i * 2) + Item->y;
			TextInfo->xmax = Item->xmax + column * columnoffset;
			TextInfo->ymax = (((Item->ymax - Item->y)/l->display_items) * (i * 2 + 1)) + Item->y;
			TextInfo->ymax += TextInfo->ymax - TextInfo->ymin;
			TextInfo->font = Item->font;
			TextInfo->flags = Item->highlightflags;

			//add to text stack...
			AddToTextStack( TextInfo );

		}
	}

	AddToFlatMenuList( Item );
}


void DrawFlatTextStatus( MENUITEM *Item )
{
	TEXTINFO *TextInfo;
	TEXT *t;

	t = (TEXT *)(Item->Variable);
	TextInfo = Item->TextInfo[1];

	TextInfo->xmin = Item->xmax + 5;
	TextInfo->ymin = Item->y;
	TextInfo->xmax = 195;
	TextInfo->ymax = Item->ymax;
	TextInfo->font = Item->font;
	TextInfo->flags = Item->highlightflags;

	TextInfo->text = (u_int8_t*)t->text;

	//format text item...
	PrintTextItem(TextInfo);
}

void DrawFlatMenuText( MENUITEM *Item )
{
	// draw text in textinfo 0
	DrawFlatMenuItem(Item);

	//allocate space for text status
	Item->TextInfo[1] = InitTextInfo();

	Item->numtextitems++;

	//add to text stack...
	AddToTextStack( Item->TextInfo[1] );
	DrawFlatTextStatus( Item );
}

void DrawLeftArrow( MENUITEM *Item )
{
	LIST *l;
	TEXTINFO *TextInfo;

	l = (LIST *)Item->Variable;

	if ( l->selected_item > 0 )
	{
		//allocate space for textinfo
		Item->TextInfo[0] = InitTextInfo();

		Item->numtextitems++;

		//write relevent info into structure
		TextInfo = Item->TextInfo[0];

		TextInfo->text = (u_int8_t*)malloc( sizeof( char ) * 2 );
		TextInfo->text[ 0 ] = 17;
		TextInfo->text[ 1 ] = 0;

		TextInfo->xmin = Item->x;
		TextInfo->ymin = Item->y;
		TextInfo->xmax = Item->xmax;
		TextInfo->ymax = Item->ymax;
		TextInfo->font = Item->font;
		TextInfo->flags = Item->highlightflags;
		TextInfo->pointer[ TextInfo->num_pointers_to_free++ ] = TextInfo->text;

		//add to text stack...
		AddToTextStack( TextInfo );

		//format text item...
		PrintTextItem(TextInfo);
	}
}

void DrawRightArrow( MENUITEM *Item )
{
	LIST *l;
	TEXTINFO *TextInfo;

	l = (LIST *)Item->Variable;

	if ( l->selected_item < ( l->items - 1 ) )
	{
		//allocate space for textinfo
		Item->TextInfo[0] = InitTextInfo();

		Item->numtextitems++;

		//write relevent info into structure
		TextInfo = Item->TextInfo[0];

		TextInfo->text = (u_int8_t*)malloc( sizeof( char ) * 2);
		TextInfo->text[ 0 ] = 16;
		TextInfo->text[ 1 ] = 0;

		TextInfo->xmin = Item->x;
		TextInfo->ymin = Item->y;
		TextInfo->xmax = Item->xmax;
		TextInfo->ymax = Item->ymax;
		TextInfo->font = Item->font;
		TextInfo->flags = Item->highlightflags;
		TextInfo->pointer[ TextInfo->num_pointers_to_free++ ] = TextInfo->text;

		//add to text stack...
		AddToTextStack( TextInfo );

		//format text item...
		PrintTextItem(TextInfo);
	}
}

void DrawFlatMenuItem( MENUITEM *Item )
{
	TEXTINFO *TextInfo;

	//allocate space for textinfo
	Item->TextInfo[0] = InitTextInfo();

	Item->numtextitems++;

	//write relevent info into structure
	TextInfo = Item->TextInfo[0];

	TextInfo->text = Item->StrPnt;
	TextInfo->xmin = Item->x;
	TextInfo->ymin = Item->y;
	TextInfo->xmax = Item->xmax;
	TextInfo->ymax = Item->ymax;
	TextInfo->font = Item->font;
	TextInfo->flags = Item->highlightflags;

	//add to text stack...
	AddToTextStack( TextInfo );

	//format text item...
	PrintTextItem(TextInfo);

}

void DrawReadyStatus(MENUITEM *Item)
{
	Item->TextInfo[0]->text = (PlayerReady[WhoIAm]) ? (u_int8_t*)WaitingForReset  : (u_int8_t*)WaitingForConfirm;
	PrintTextItem(Item->TextInfo[0]);
}

void DrawReadyButton( MENUITEM *Item )
{
	DrawFlatMenuItem( Item );
	DrawReadyStatus(Item);
}

void PlayerConfirm( MENUITEM *Item )
{
	PlayerReady[WhoIAm] = !PlayerReady[WhoIAm];
	DrawReadyStatus(Item);

	if (PlayerReady[WhoIAm])
		NoTeamSelect = true;
	else
		NoTeamSelect = false;
}

TEXTINFO * DrawFlatRadioBtnStatus( MENUITEM *Item )
{

	TEXTINFO *TextInfo;

	TextInfo = Item->TextInfo[1];

	if (TextInfo)
	{
		TextInfo->xmin = Item->x - 10;
		TextInfo->ymin = Item->y;
		TextInfo->xmax = Item->x - 2;
		TextInfo->ymax = Item->ymax;
		TextInfo->font = Item->font;
		TextInfo->flags = Item->highlightflags;

		if ( *((int *)(Item->Variable)) == (int)(intptr_t) Item->Value )
		{
			TextInfo->text = (u_int8_t*)RadioBtnSelected;
		}else
		{
			TextInfo->text = (u_int8_t*)RadioBtnNotSelected;
		}

		//format text item...
		PrintTextItem(TextInfo);
	}

	return TextInfo;
}


TEXTINFO * DrawFlatToggleStatus( MENUITEM *Item )
{
	TEXTINFO *TextInfo;
	const char * status;

	if ( *(bool *)(Item->Variable ) )
	{
		status = ToggleStatusOn;
	}
	else
	{
		status = ToggleStatusOff;
	}

	//write relevent info into structure
	TextInfo = Item->TextInfo[1];

	TextInfo->text = (u_int8_t*)status;
	TextInfo->xmin = Item->xmax + 5;
	TextInfo->ymin = Item->y;
	TextInfo->xmax = Item->xmax + 45;
	TextInfo->ymax = Item->ymax;
	TextInfo->font = Item->font;
	TextInfo->flags = Item->highlightflags;

	//format text item...
	PrintTextItem(TextInfo);

	return TextInfo;
}

void SelectFlatRadioButton( MENUITEM *Item )
{
	MENUITEM *TempItem;

	SelectRadioButton(Item);

	for( TempItem = CurrentMenu->Item ; TempItem->x >= 0 ; TempItem++ )
	{
		if (TempItem->Variable == Item->Variable)
		{
			DrawFlatRadioBtnStatus(TempItem);
		}
	}
}

void SelectFlatMenuToggle( MENUITEM *Item )
{
	if (VDU_Ready)
	{
		SelectToggle(Item);
		DrawFlatToggleStatus(Item);
	}

}

void SelectMultiToggle( MENUITEM *Item )
{
	if (VDU_Ready)
	{
		if ( Item->Variable )
		{
			*(bool *)(Item->Variable) = !*(bool *)(Item->Variable);
			if ( Item->Value )
			{
				*(bool *)(Item->Value) = !*(bool *)(Item->Value);
			}
		}

		DrawFlatToggleStatus(Item);
	}
}


void DrawFlatMenuToggle( MENUITEM *Item )
{
	// draw text in textinfo 0
	DrawFlatMenuItem(Item);

	//allocate space for toggle status
	Item->TextInfo[1] = InitTextInfo();

	Item->numtextitems++;

	//add to text stack...
	AddToTextStack( DrawFlatToggleStatus(Item) );

}


void SelectFlatMenuKey( MENUITEM *Item )
{
	MenuState = MENUSTATE_Keydef2;
	Item->TextInfo[0]->highlighttype = HighlightType::Static;
	KeyItem = Item;
}

void CheckKeysForChanges( void )
{
	MENUITEM *Item;
	VirtualKeycode keycode;
	const char *keyword;
	DEFKEY *kdef;

	for( Item = CurrentMenu->Item ; Item->x >= 0 ; Item++ )
	{
		if( Item->FuncDraw == DrawFlatMenuKey )
		{
			kdef = (DEFKEY *)(Item->Variable);
			keycode = kdef->def->key[ kdef->selected_key ];
			if ( keycode )
			{
				keyword = (char *) key_name( keycode );
				if ( !keyword )
					keyword = EmptyString;
			}
			else
				keyword = UndefinedKey;

			Item->TextInfo[0]->text = (u_int8_t*)keyword;
		}
		else if ( Item->FuncDraw == DrawFlatMenuKeyLeftArrow )
		{
			const char * arrow;

			arrow = EmptyString;
			if ( Item->Variable )
			{
				kdef = (DEFKEY *)(Item->Variable);
				if ( kdef->def->keys > 1 && kdef->selected_key > 0 )
				{
					arrow = "\021"; // = 17
				}
			}
			Item->TextInfo[ 0 ]->text = (u_int8_t*)arrow;
		}
		else if ( Item->FuncDraw == DrawFlatMenuKeyRightArrow )
		{
			const char *arrow;

			arrow = EmptyString;
			if ( Item->Variable )
			{
				kdef = (DEFKEY *)(Item->Variable);
				if ( kdef->def->keys > 1 && kdef->selected_key < kdef->def->keys - 1 )
				{
					arrow = "\020"; // = 16
				}
			}
			Item->TextInfo[ 0 ]->text = (u_int8_t*)arrow;
		}
		else if ( Item->FuncDraw == DrawFlatMenuKeyNum )
		{
			Item->TextInfo[ 0 ]->text[ 0 ] = 0;
			if ( Item->Variable )
			{
				kdef = (DEFKEY *)(Item->Variable);
				if ( kdef->def->keys > 1 )
				{
					snprintf( (char*)Item->TextInfo[ 0 ]->text, KEYDEF_LABEL_SIZE, "%d/%d", kdef->selected_key + 1, kdef->def->keys );
				}
			}
		}
	}
}

void DrawFlatMenuKeyText( MENUITEM *Item )
{
	DEFKEY *kdef;
	VirtualKeycode keycode;
	const char * keyword = nullptr;
	TEXTINFO *TextInfo;

	if ( Item->Variable )
	{
		kdef = (DEFKEY *)(Item->Variable);
		keycode = kdef->def->key[ kdef->selected_key ];
		if ( keycode )
		{
			keyword = (char *) key_name( keycode );
			if ( !keyword )
				keyword = EmptyString;
		}
		else
			keyword = UndefinedKey;
	}

	//write relevent info into structure
	TextInfo = Item->TextInfo[0];

	TextInfo->text = (u_int8_t*)keyword;
	TextInfo->xmin = Item->x;
	TextInfo->ymin = Item->y;
	TextInfo->xmax = Item->xmax;
	TextInfo->ymax = Item->ymax;
	TextInfo->font = Item->font;
	TextInfo->flags = Item->highlightflags;

	//format text item...
	PrintTextItem(TextInfo);

}

void DrawFlatMenuKey( MENUITEM *Item )
{

	//allocate space for textinfo
	Item->TextInfo[0] = InitTextInfo();

	Item->numtextitems++;

	//add to text stack...
	AddToTextStack( Item->TextInfo[0] );

	DrawFlatMenuKeyText(Item);
}

void DrawFlatMenuKeyNum( MENUITEM *Item )
{
	DEFKEY *kdef;
	TEXTINFO *TextInfo;

	if ( Item->Variable )
	{
		kdef = (DEFKEY *)(Item->Variable);

		//allocate space for textinfo
		Item->TextInfo[0] = InitTextInfo();

		Item->numtextitems++;

		//write relevent info into structure
		TextInfo = Item->TextInfo[0];

		TextInfo->text = (u_int8_t*)malloc( KEYDEF_LABEL_SIZE );
		if ( kdef->def->keys > 1 )
		{
			snprintf( (char*)TextInfo->text, KEYDEF_LABEL_SIZE, "%d/%d", kdef->selected_key + 1, kdef->def->keys );
		}
		else
			TextInfo->text[ 0 ] = 0;

		TextInfo->xmin = Item->x;
		TextInfo->ymin = Item->y;
		TextInfo->xmax = Item->xmax;
		TextInfo->ymax = Item->ymax;
		TextInfo->font = Item->font;
		TextInfo->flags = Item->highlightflags;
		TextInfo->pointer[ TextInfo->num_pointers_to_free++ ] = TextInfo->text;

		//add to text stack...
		AddToTextStack( TextInfo );

		//format text item...
		PrintTextItem(TextInfo);
	}
}

void DrawFlatMenuKeyLeftArrowText( MENUITEM *Item )
{
	DEFKEY *kdef;
	const char * arrow;
	TEXTINFO *TextInfo;

	arrow = EmptyString;
	if ( Item->Variable )
	{
		kdef = (DEFKEY *)(Item->Variable);
		if ( kdef->def->keys > 1 && kdef->selected_key > 0 )
		{
			arrow = "\021"; // = 17
		}
	}

	//write relevent info into structure
	TextInfo = Item->TextInfo[0];

	TextInfo->text = (u_int8_t*)arrow;
	TextInfo->xmin = Item->x;
	TextInfo->ymin = Item->y;
	TextInfo->xmax = Item->xmax;
	TextInfo->ymax = Item->ymax;
	TextInfo->font = Item->font;
	TextInfo->flags = Item->highlightflags;

	//format text item...
	PrintTextItem(TextInfo);

}

void DrawFlatMenuKeyLeftArrow( MENUITEM *Item )
{

	//allocate space for textinfo
	Item->TextInfo[0] = InitTextInfo();

	Item->numtextitems++;

	//add to text stack...
	AddToTextStack( Item->TextInfo[0] );

	DrawFlatMenuKeyLeftArrowText(Item);
}


void DrawFlatMenuKeyRightArrowText( MENUITEM *Item )
{
	DEFKEY *kdef;
	const char * arrow;
	TEXTINFO *TextInfo;

	arrow = EmptyString;
	if ( Item->Variable )
	{
		kdef = (DEFKEY *)(Item->Variable);
		if ( kdef->def->keys > 1 && kdef->selected_key < kdef->def->keys - 1 )
		{
			arrow = "\020"; // = 16
		}
	}

	//write relevent info into structure
	TextInfo = Item->TextInfo[0];

	TextInfo->text = (u_int8_t*)arrow;
	TextInfo->xmin = Item->x;
	TextInfo->ymin = Item->y;
	TextInfo->xmax = Item->xmax;
	TextInfo->ymax = Item->ymax;
	TextInfo->font = Item->font;
	TextInfo->flags = Item->highlightflags;

	//format text item...
	PrintTextItem(TextInfo);

}

void DrawFlatMenuKeyRightArrow( MENUITEM *Item )
{

	//allocate space for textinfo
	Item->TextInfo[0] = InitTextInfo();

	Item->numtextitems++;

	//add to text stack...
	AddToTextStack( Item->TextInfo[0] );

	DrawFlatMenuKeyRightArrowText(Item);
}


void DrawFlatRadioButton( MENUITEM *Item )
{

	// draw text in textinfo 0
	DrawFlatMenuItem(Item);

	//allocate space for toggle status
	Item->TextInfo[1] = InitTextInfo();

	Item->numtextitems++;

	//add to text stack...
	AddToTextStack( DrawFlatRadioBtnStatus(Item) );
}


void DrawFlatSliderStatus( MENUITEM *Item )
{
	TEXTINFO *TextInfo;
	SLIDER *slider;
	int num;
	int slidertype;
	int offset;
	const char *uservalue;

	slider = GetSlider ( Item, &slidertype );

	if (slider->value == slider->oldvalue)
		return;
	else
		slider->oldvalue = slider->value;

	TextInfo = Item->TextInfo[1];

	switch (slidertype)
	{
	case SLIDER_Time:
		switch (slider->value)
		{
		case 0:
			num = snprintf( (char*)TextInfo->text, MAXSLIDERINFOLENGTH, LT_NoLimit/*"no limit"*/ );
			break;
		case 1:
			num = snprintf( (char*)TextInfo->text, MAXSLIDERINFOLENGTH, LT_OneMinute/*"1 min"*/ );
			break;
		default:
			num = snprintf( (char*)TextInfo->text, MAXSLIDERINFOLENGTH, LT_ManyMinutes/*"%d mins"*/, slider->value );
			break;
		}
		offset = 5;
		break;
	case SLIDER_Value:
		num = snprintf( (char*)TextInfo->text, MAXSLIDERINFOLENGTH, "%d", slider->value );
		offset = 5;
		break;
	case SLIDER_Percent:
		num = snprintf( (char*)TextInfo->text, MAXSLIDERINFOLENGTH, "%d %%", slider->value );
		offset = 58;
		break;
	case SLIDER_Sensitivity:
		num = snprintf( (char*)TextInfo->text, MAXSLIDERINFOLENGTH, "%d", slider->value );
		offset = 58;
		break;
	case SLIDER_Bike:
		num = 0;
		TextInfo->text = (u_int8_t*)EmptyString;
		offset = 0;
		break;
	case SLIDER_User:
		if ( slider->FuncUser )
		{
			uservalue = slider->FuncUser( slider );
			if ( uservalue )
			{
				copy_string( (char*)TextInfo->text, MAXSLIDERINFOLENGTH, uservalue );
				num = strlen( (char*)TextInfo->text );
			}
			else
			{
				num = snprintf( (char*)TextInfo->text, MAXSLIDERINFOLENGTH, LT_NoValue/*"no value" */);
			}
		}
		else
		{
			num = snprintf( (char*)TextInfo->text, MAXSLIDERINFOLENGTH, "no func" );
		}
		offset = 5;
		break;
	default:
		num = snprintf( (char*)TextInfo->text, MAXSLIDERINFOLENGTH, "%.0f%%", ((float)slider->value / (float)slider->max) * 100.0F );
		offset = 58;
		break;
	}
	if ( num >= MAXSLIDERINFOLENGTH )	// the label was cut short to fit
		Msg( "DrawFlatSliderStatus() slider label longer than %d characters\n", MAXSLIDERINFOLENGTH - 1 );
	TextInfo->xmin = Item->xmax + offset;
	TextInfo->ymin = Item->y;
	TextInfo->xmax = Item->xmax + 100;
	TextInfo->ymax = Item->ymax;
	TextInfo->font = Item->font;
	TextInfo->flags = Item->highlightflags;

	//format text item...
	PrintTextItem(TextInfo);
}

void UpdateSlider (MENUITEM *Item)
{
	float xmin, xmax, ymin, ymax;
	SLIDER *Slider;
	int slidertype, space, decreaseY;
	float width, height;
	float frac;

	Slider = GetSlider ( Item, &slidertype );

	frac = Slider->timer * ((float)( Slider->max - Slider->min ) / (float)Slider->max);
	frac += 1.0F - ((float)( Slider->max - Slider->min ) / (float)Slider->max);

	if (slidertype == SLIDER_Bike)
	{
		space = 1;
		width = 40.0F;
		decreaseY = 1;
	}else
	{
		space = 3;
		width = 50.0F;
		decreaseY = 2;
	}

	xmin = (Item->xmax + space + VDUoffsetX) * ModeScaleX;
	xmax = (Item->xmax + space + frac * width + VDUoffsetX) * ModeScaleX;

	ymin = (Item->y + VDUoffsetY + decreaseY) * ModeScaleY;
	ymax = (Item->ymax + VDUoffsetY - decreaseY) * ModeScaleY;

	height = (float)floorf(ymax - ymin);

	xmin = (float)ceilf(xmin);
	xmax = (float)ceilf(xmax);
	ymin = (float)floorf(ymin);
	ymax = ymin + height;

	ScrPolys[Slider->poly].x1 = xmin;
	ScrPolys[Slider->poly].y1 = ymin;
	ScrPolys[Slider->poly].x2 = xmin;
	ScrPolys[Slider->poly].y2 = ymax;
	ScrPolys[Slider->poly].x3 = xmax;
	ScrPolys[Slider->poly].y3 = ymax;
	ScrPolys[Slider->poly].x4 = xmax;
	ScrPolys[Slider->poly].y4 = ymin;

	ScrPolys[Slider->poly].Col1.R = 0;
	ScrPolys[Slider->poly].Col1.G = 32;
	ScrPolys[Slider->poly].Col1.B = 0;
	ScrPolys[Slider->poly].Col1.Trans = 255;
	ScrPolys[Slider->poly].Col2.R = (u_int8_t)(64.0F * frac);
	ScrPolys[Slider->poly].Col2.G = (u_int8_t)(223.0F * frac + 32.0F);
	ScrPolys[Slider->poly].Col2.B = (u_int8_t)(64.0F * frac);
	ScrPolys[Slider->poly].Col2.Trans = 255;
	ScrPolys[Slider->poly].Col3.R = (u_int8_t)(64.0F * frac);
	ScrPolys[Slider->poly].Col3.G = (u_int8_t)(223.0F * frac + 32.0F);
	ScrPolys[Slider->poly].Col3.B = (u_int8_t)(64.0F * frac);
	ScrPolys[Slider->poly].Col3.Trans = 255;
	ScrPolys[Slider->poly].Col4.R = 0;
	ScrPolys[Slider->poly].Col4.G = 32;
	ScrPolys[Slider->poly].Col4.B = 0;
	ScrPolys[Slider->poly].Col4.Trans = 255;

}

SLIDER *GetSlider( MENUITEM *Item, int *slidertype )
{
	int feature;
	SLIDER *slider;

	if (Item->FrameNo)
		*slidertype = Item->FrameNo;
	else
		*slidertype = SLIDER_Normal;

	if (*slidertype == SLIDER_Bike)
	{
		feature = *((int *) (Item->Variable));
		slider = &BikeFeatureSlider[OldSelectedBike][feature];
	}else
	slider = (SLIDER *) (Item->Variable);

	return slider;
}

void DrawFlatMenuSlider( MENUITEM *Item )
{
	SLIDER *slider;
	bool SliderStored;
	int i;
	int slidertype;

	slider = GetSlider ( Item, &slidertype );

	slider->timer = 0.0F;
	slider->dt = framelag/( SLIDERSPEED * 60.0F);
	slider->redraw_req = true;
	slider->poly = INDEX_NONE;
	slider->oldvalue = -1;

	SliderStored = false;

	for (i=0; i<MAXSLIDERSPERMENU; i++)
	{
		if (!ActiveSliderItem[i].Item)
		{
			ActiveSliderItem[i].Item = Item;
			SliderStored = true;
			break;
		}
	}
	if (!SliderStored)
	{
		Msg("Title.c: DrawFlatMenuSlider() unable to store slider (increase MAXSLIDERSPERMENU?)\n");
		exit(1);
	}

	if (slidertype == SLIDER_Normal || slidertype == SLIDER_Bike || slidertype == SLIDER_Percent || slidertype == SLIDER_Sensitivity )
	{
		slider->poly = FindFreeScrPoly();

		if (slider->poly == INDEX_NONE)
		{
			Msg("Title.c: DrawFlatMenuSlider() unable to allocate screen poly\n");
			exit(1);
		}

		ScrPolys[slider->poly].Type = SCRTYPE_Normal;
		ScrPolys[slider->poly].Flags = SCRFLAG_UseCoords;
		ScrPolys[slider->poly].Type = SCRTYPE_Normal;

		ScrPolys[slider->poly].Col1.R = 0;
		ScrPolys[slider->poly].Col1.G = 32;
		ScrPolys[slider->poly].Col1.B = 0;
		ScrPolys[slider->poly].Col1.Trans = 0;
		ScrPolys[slider->poly].Col2.R = 64;
		ScrPolys[slider->poly].Col2.G = 255;
		ScrPolys[slider->poly].Col2.B = 64;
		ScrPolys[slider->poly].Col2.Trans = 0;
		ScrPolys[slider->poly].Col3.R = 64;
		ScrPolys[slider->poly].Col3.G = 255;
		ScrPolys[slider->poly].Col3.B = 64;
		ScrPolys[slider->poly].Col3.Trans = 0;
		ScrPolys[slider->poly].Col4.R = 0;
		ScrPolys[slider->poly].Col4.G = 32;
		ScrPolys[slider->poly].Col4.B = 0;
		ScrPolys[slider->poly].Col4.Trans = 0;

		ScrPolys[slider->poly].Frame = 238.0F;
		ScrPolys[slider->poly].Frm_Info = nullptr;
		AddScrPolyToTPage( slider->poly, GetTPage( nullptr, 0 ) );

		UpdateSlider ( Item );
	}
	// draw text in textinfo 0
	DrawFlatMenuItem(Item);

	//allocate space for slider status
	Item->TextInfo[1] = InitTextInfo();

	//allocate space for slider info string
	Item->TextInfo[1]->text = (u_int8_t*)malloc ( sizeof (char) * MAXSLIDERINFOLENGTH );

	if (!Item->TextInfo[1]->text)
	{	Msg("Title.c   DrawFlatMenuSlider:  unable to allocate memory\n");
		exit(1);
	}

	Item->TextInfo[1]->pointer[Item->TextInfo[1]->num_pointers_to_free++] = Item->TextInfo[1]->text;

	Item->numtextitems++;

	DrawFlatSliderStatus(Item);

	//add to text stack...
	AddToTextStack( Item->TextInfo[1] );

}

void ProcessFlatSliders(void)
{
	int i, slidertype;
	SLIDER *slider;
	float ReqFraction;

	for (i=0; i<MAXSLIDERSPERMENU; i++)
	{
		if (ActiveSliderItem[i].Item)
		{
			slider = GetSlider ( ActiveSliderItem[i].Item, &slidertype );

			if (slider->redraw_req)
			{
				RedrawFlatMenuSlider(ActiveSliderItem[i].Item);
			}

			ReqFraction = (float)(slider->value - slider->min) / (float)(slider->max - slider->min);
			if (slider->timer < 0.0F)
				continue;
			slider->timer += slider->dt;
			if (( (slider->timer >= ReqFraction ) && ( slider->dt > 0.0F ) ) ||
				( (slider->timer <= ReqFraction ) && ( slider->dt < 0.0F ) ))
			{
				slider->timer = ReqFraction;
				if (slider->poly != INDEX_NONE)
					UpdateSlider(ActiveSliderItem[i].Item);
				slider->timer = -1.0F;
			}else
			{
				if (slider->poly != INDEX_NONE)
					UpdateSlider(ActiveSliderItem[i].Item);
			}

		}
	}
}

void RedrawFlatMenuSlider( MENUITEM *Item )
{
	SLIDER *slider;
	int slidertype;

	slider = GetSlider ( Item, &slidertype );

	slider->redraw_req = false;

	DrawFlatSliderStatus(Item);

	if (slidertype == SLIDER_Normal || slidertype == SLIDER_Percent || slidertype == SLIDER_Sensitivity )
	{

		if (slider->timer < 0.0F)
			slider->timer = (slider->oldvalue - (float)slider->min) / (float)(slider->max - slider->min);

		if (slider->value != slider->oldvalue)
		{
			if (slider->value > slider->oldvalue)
				slider->dt = (float)fabsf(slider->dt);
			else
				slider->dt = 0.0F - (float)fabsf(slider->dt);
		}
	}
}

void DrawFlatMenuName( MENUITEM *Item )
{
	char *var;
	TEXTINFO *TextInfo;

	var = (char*)Item->Variable;

	//allocate space for textinfo
	Item->TextInfo[0] = InitTextInfo();
	Item->numtextitems++;

	//write relevent info into structure
	TextInfo = Item->TextInfo[0];

	TextInfo->text = (u_int8_t*)var;
	TextInfo->xmin = Item->x;
	TextInfo->ymin = Item->y;
	TextInfo->xmax = Item->xmax;
	TextInfo->ymax = Item->ymax;
	TextInfo->font = Item->font;
	TextInfo->flags = Item->highlightflags;

	if (Item->highlightflags & TEXTFLAG_CheckForRefresh)
	{
		copy_string( (char*)TextInfo->oldtext, sizeof( TextInfo->oldtext ), (char*)TextInfo->text );
	}

	//add to text stack...
	AddToTextStack( TextInfo );

	//format text item...
	PrintTextItem(TextInfo);

}

void DrawGeneralWeaponText( MENUITEM *Item )
{
	int i, offset, Total_Slots, line;
	TEXTINFO *TextInfo;

	Total_Slots = 12;

	for (i = 0; i < MaxWeapons; i++)
	{
		if (i < MaxWeapons - Num_Unused_Weapons)
		{
			offset = 0;
			line = i;
		}
		else
		{
			offset = Item->xmax + 5;
			line = i - (MaxWeapons - Num_Unused_Weapons);
		}

		TextInfo = Item->TextInfo[i];

		// if the same as existing item, no need to redraw...
		if ((TextInfo->xmin == Item->x + offset) &&
			(TextInfo->ymin == (((Item->ymax - Item->y)/Total_Slots) * line) + Item->y) &&
			(TextInfo->text == (u_int8_t*)DescriptionList[WeaponList[i]]))
			continue;

		TextInfo->xmin = Item->x + offset;
		TextInfo->ymin = (((Item->ymax - Item->y)/Total_Slots) * line) + Item->y;

		TextInfo->text = (u_int8_t*)DescriptionList[WeaponList[i]];

		TextInfo->xmax = Item->xmax + offset;
		TextInfo->ymax = (((Item->ymax - Item->y)/Total_Slots) * (line + 1)) + Item->y;
		TextInfo->font = Item->font;
		TextInfo->flags = Item->highlightflags;

		PrintTextItem(TextInfo);

	}


}

static u_int16_t GetNumUsed( int16_t *priority, bool *valid, u_int16_t /*Max*/ )
{
	u_int16_t i, unused;

	unused = 0;

	for ( i = 0; i < MaxWeapons; i++ )
	{
		if ( ( priority[ i ] < 0 ) && ( valid[ i ] ) )
		{
			unused++;
		}
	}

	return unused;
}

void DrawPrimaryWeapons( MENUITEM *Item )
{
	MaxWeapons = MAX_PRIMARY_WEAPONS;
	PriorityList = Config.primary_priority;
	OrderList = Config.primary_order;
	DescriptionList = PrimaryDescription;
	WeaponValid = PrimaryValid;

	Num_Unused_Weapons = GetNumUsed( PriorityList, WeaponValid, MaxWeapons );
	DrawGeneralWeapons( Item );
}

void DrawSecondaryWeapons( MENUITEM *Item )
{
	MaxWeapons = MAX_SECONDARY_WEAPONS;
	PriorityList = Config.secondary_priority;
	OrderList = Config.secondary_order;
	DescriptionList = SecondaryDescription;
	WeaponValid = SecondaryValid;

	Num_Unused_Weapons = GetNumUsed( PriorityList, WeaponValid, MaxWeapons );
	DrawGeneralWeapons( Item );
}

void StoreWeaponOrder( MENU * /*Menu*/ )
{
	int i;

	for (i = 0; i < MaxWeapons - Num_Unused_Weapons; i++)
	{
		OrderList[i] = WeaponList[i];
		PriorityList[WeaponList[i]] = i;
	}

	for ( ; i < MaxWeapons; i++ )
	{
		OrderList[i] = -1;
		PriorityList[WeaponList[i]] = -1;
	}

	{
		*player_config = Config;
		write_config( player_config, biker_config );
	}
}

void DrawGeneralWeapons( MENUITEM *Item )
{
	int i, num_weapons;

	bool used[ MAX( MAX_PRIMARY_WEAPONS, MAX_SECONDARY_WEAPONS ) ];

	memset( used, false, MAX( MAX_PRIMARY_WEAPONS, MAX_SECONDARY_WEAPONS ) * sizeof ( bool ) );

	SelectedWeapon = 0;
	WeaponItem = Item;
	WeaponOrderStatus = WEAPON_ChoosingFirst;
	for (i = 0; i < MaxWeapons; i++)
	{
		Item->TextInfo[i] = InitTextInfo();
		Item->numtextitems++;
		AddToTextStack( Item->TextInfo[i] );
		Item->TextInfo[i]->highlight = false;
		Item->TextInfo[i]->highlighttype = HighlightType::Pulsing;
	}

	num_weapons = 0;
	for ( i = 0; i < MaxWeapons; i++ )
	{
		if ( ( OrderList[ i ] != -1 ) && ( !used[ OrderList[ i ] ] ) )
		{
			if ( WeaponValid[ OrderList[ i ] ] )
			{
				WeaponList[ num_weapons++ ] = OrderList[ i ];
				used[ OrderList[ i ] ] = true;
			}
		}
	}

	for ( i = num_weapons; i < MaxWeapons; i++ )
	{
		for ( i = 0; i < MaxWeapons; i++ )
		{
			if ( !used[ i ] && WeaponValid[ i ] )
				WeaponList[ num_weapons++ ] = i;
		}
	}

	MaxWeapons = num_weapons;

	DrawGeneralWeaponText( Item );
	Item->TextInfo[0]->highlight = true;
	Item->TextInfo[0]->highlighttype = HighlightType::Pulsing;

	MenuState = MENUSTATE_WeaponOrder;
}

/*===================================================================
	Procedure	:		Processes menu items for VDU menus
	Input		:		ptr to menu
	Output		:		nothing
===================================================================*/
void ProcessVduItems( MENU *Menu )
{
	MENUITEM *Item;
	if(!Menu)return;
	for( Item = Menu->Item ; Item->x >= 0 ; Item++ )
	{	if( Item->FuncDraw )
		{
			Item->FuncDraw( Item );
		}
	}
}

void KillTextInfo ( TEXTINFO *TextInfo )
{
	int i;

	if ( TextInfo )
	{
		while(TextInfo->num_pointers_to_free)
		{	free(TextInfo->pointer[TextInfo->num_pointers_to_free - 1]);
			TextInfo->num_pointers_to_free--;
		}
		free (TextInfo);
		// remove ptr from stack...
		for ( i = 0; i < TextStackLevel; i++ )
		{
			if ( TextStack[ i ] == TextInfo )
			{
				TextStack[ i ] = nullptr;
				break;
			}
		}
		TextInfo = nullptr;
	}
}

/*===================================================================
	Procedure	:		clears everything from the VDU
	Input		:		nothing
	Output		:		nothing
===================================================================*/
void VduClear ( void )
{
	int i, slidertype;
	MENUITEM *Item;
	SLIDER *slider;

	NewTextCharDisplayed = false;


	for (i=0; i<TextStackLevel; i++)
		if ( TextStack[ i ] )
		{
			TextStack[i]->boxdone = false;
		KillTextInfo( TextStack[i] );
	}

	TextStackLevel = 0;

	if(LastMenu)
		for( Item = LastMenu->Item ; Item->x >= 0 ; Item++ )
			Item->numtextitems = 0;


	// kill all polys used for boxes...
	for (i=0; i<CurrentScreenPoly; i++)
	{
		KillUsedScrPoly( screenpoly[i] );
		screenpoly[i] = INDEX_NONE;
	}

	CurrentScreenPoly = 0;

	for (i=0; i<MAXSLIDERSPERMENU; i++)
		if (ActiveSliderItem[i].Item)
		{
			slider = GetSlider ( ActiveSliderItem[i].Item, &slidertype );
		if (slider->poly != INDEX_NONE)
		{
			KillUsedScrPoly( slider->poly );
			slider->poly = INDEX_NONE;
		}
		ActiveSliderItem[i].Item = nullptr;
	}

	PlaySfx( SFX_VduClear, 0.4F );

}

/*********************************************************************************************************
start of VDU text routines
*********************************************************************************************************/

bool Plot2dBox (TEXTINFO *TextInfo)
{
	u_int8_t r, g, b;

	screenpoly[CurrentScreenPoly] = FindFreeScrPoly();
	if( screenpoly[CurrentScreenPoly] != INDEX_NONE )
	{

		ScrPolys[screenpoly[CurrentScreenPoly]].Type = SCRTYPE_Normal;
		ScrPolys[screenpoly[CurrentScreenPoly]].Flags = SCRFLAG_UseCoords;
		ScrPolys[screenpoly[CurrentScreenPoly]].R = 255;
		ScrPolys[screenpoly[CurrentScreenPoly]].G = 255;
		ScrPolys[screenpoly[CurrentScreenPoly]].B = 255;
		ScrPolys[screenpoly[CurrentScreenPoly]].Trans = 255;
		ScrPolys[screenpoly[CurrentScreenPoly]].Xscale = 1.0F;
		ScrPolys[screenpoly[CurrentScreenPoly]].Yscale = 1.0F;
		ScrPolys[screenpoly[CurrentScreenPoly]].Frame = 11.0F;
		ScrPolys[screenpoly[CurrentScreenPoly]].Frm_Info = nullptr;
		ScrPolys[screenpoly[CurrentScreenPoly]].x1 = ((float)TextInfo->xmin + VDUoffsetX) * ModeScaleX;
		ScrPolys[screenpoly[CurrentScreenPoly]].y1 = ((float)TextInfo->ymin + VDUoffsetY) * ModeScaleY;
		ScrPolys[screenpoly[CurrentScreenPoly]].x2 = ((float)TextInfo->xmax + VDUoffsetX) * ModeScaleX;
		ScrPolys[screenpoly[CurrentScreenPoly]].y2 = ((float)TextInfo->ymin + VDUoffsetY) * ModeScaleY;
		ScrPolys[screenpoly[CurrentScreenPoly]].x3 = ((float)TextInfo->xmax + VDUoffsetX) * ModeScaleX;
		ScrPolys[screenpoly[CurrentScreenPoly]].y3 = ((float)TextInfo->ymax + VDUoffsetY) * ModeScaleY;
		ScrPolys[screenpoly[CurrentScreenPoly]].x4 = ((float)TextInfo->xmin + VDUoffsetX) * ModeScaleX;
		ScrPolys[screenpoly[CurrentScreenPoly]].y4 = ((float)TextInfo->ymax + VDUoffsetY) * ModeScaleY;
		AddScrPolyToTPage(screenpoly[CurrentScreenPoly], GetTPage( nullptr, 0 ) );

		r = 255; g = 255; b = 255;

		ScrPolys[screenpoly[CurrentScreenPoly]].Col1.R = r;
		ScrPolys[screenpoly[CurrentScreenPoly]].Col1.G = g;
		ScrPolys[screenpoly[CurrentScreenPoly]].Col1.B = b;
		ScrPolys[screenpoly[CurrentScreenPoly]].Col1.Trans = 255;
		ScrPolys[screenpoly[CurrentScreenPoly]].Col2.R = r;
		ScrPolys[screenpoly[CurrentScreenPoly]].Col2.G = g;
		ScrPolys[screenpoly[CurrentScreenPoly]].Col2.B = b;
		ScrPolys[screenpoly[CurrentScreenPoly]].Col2.Trans = 255;
		ScrPolys[screenpoly[CurrentScreenPoly]].Col3.R = r;
		ScrPolys[screenpoly[CurrentScreenPoly]].Col3.G = g;
		ScrPolys[screenpoly[CurrentScreenPoly]].Col3.B = b;
		ScrPolys[screenpoly[CurrentScreenPoly]].Col3.Trans = 255;
		ScrPolys[screenpoly[CurrentScreenPoly]].Col4.R = r;
		ScrPolys[screenpoly[CurrentScreenPoly]].Col4.G = g;
		ScrPolys[screenpoly[CurrentScreenPoly]].Col4.B = b;
		ScrPolys[screenpoly[CurrentScreenPoly]].Col4.Trans = 255;

		CurrentScreenPoly++;
	}
	else
		return false;

	return true;

}

int GetScreenFont(int fontsize)
{
	// was the highest settings around for 512
	TEXTINFO_TextSpace = 2.0F;
	TEXTINFO_LineSpace = 2.0F * ModeScaleY;
	// adding fontsize moves it up to medium or large in the array
	return FONT_512X384_Small + fontsize;
}

bool FormatTextItem(int start, int end, TEXTINFO *TextInfo, bool *newline)
{
	int i,font;
	float TotalWidth, RemainingWidth, WordWidth, TrailingSpaceWidth, TotalHeight, PreviousHeight;
	bool TrailingSpace, ForceNewLineNext;
	u_int16_t CurrentChar;
	float xmin, xmax, ymin, ymax;

	BIT_INFO	*	Bit_Ptr;
	BOX_INFO	*	Box_Ptr;
	OFF_INFO	*	Off_Ptr;

	*newline = false;


	xmin = TextInfo->xmin * ModeScaleX;
	xmax = TextInfo->xmax * ModeScaleX;
	ymin = TextInfo->ymin * ModeScaleY;
	ymax = TextInfo->ymax * ModeScaleY;

	TotalWidth = (float)(xmax - xmin);
	TotalHeight = (float)(ymax - ymin);
	RemainingWidth = xmax - TEXTINFO_currentx - xmin;

	font = GetScreenFont(TextInfo->font);

	//find total width of word...
	WordWidth = 0.0F;
	TrailingSpace = false;
	ForceNewLineNext = false;

	//store current height, as it will be needed if text wraps...
	PreviousHeight = TEXTINFO_currentheight;
	TEXTINFO_currentheight = 0.0F;

	for (i = start; i <= end; i++)
	{
		CurrentChar = TextLookup[font][TextInfo->text[i]];

		if ((CurrentChar) || (TextInfo->text[i] == '~'))
		{
			Bit_Ptr = ( Title_Fonts_Header->Bit_Info + (int16_t)(CurrentChar) );
			Off_Ptr = ( Title_Fonts_Header->Off_Info + Bit_Ptr->startbit );
			Box_Ptr = ( Title_Fonts_Header->Box_Info + ( Off_Ptr->box & 0x0fff ) );

			WordWidth += Box_Ptr->xsize * VduScaleX;


			if ( i == end)
			{
				if (TextInfo->text[i] == ' ')
					TrailingSpace = true;
				if (TextInfo->text[i] == '~')
					ForceNewLineNext = true;

			}else
			WordWidth += TEXTINFO_TextSpace; //add a space between characters


			if (Box_Ptr->ysize * VduScaleY > TEXTINFO_currentheight)
				TEXTINFO_currentheight = Box_Ptr->ysize * VduScaleY;

		}
	}

	Bit_Ptr = ( Title_Fonts_Header->Bit_Info + (int16_t)(TextLookup[font][' ']) );
	Off_Ptr = ( Title_Fonts_Header->Off_Info + Bit_Ptr->startbit );
	Box_Ptr = ( Title_Fonts_Header->Box_Info + ( Off_Ptr->box & 0x0fff ) );

	TrailingSpaceWidth = Box_Ptr->xsize * VduScaleX;


	// if word is too long for bounding box...
	if (WordWidth > TotalWidth)
	{
		if (TextInfo->flags & TEXTFLAG_ForceFit)
		{
			TextInfo->force_fit = true;
			return false;
		}

		if (TrailingSpace)
		{
			if (WordWidth - TrailingSpaceWidth > TotalWidth)
				return false;
			else
			{	end--;	//word will fit without trailing space, so reduce end pointer
				WordWidth -= TrailingSpaceWidth;
			}
		}
		else
			return false;
	}


	// if word will not fit on current line...
	if ((WordWidth > RemainingWidth) || ForceNewLine)
	{

		//try stripping trailing space if any...
		if (TrailingSpace && (RemainingWidth >= WordWidth - TrailingSpaceWidth) && !ForceNewLine)
		{	end--;
			WordWidth -= TrailingSpaceWidth;
		}
		else
		{
			if (TEXTINFO_currenty + PreviousHeight + TEXTINFO_currentheight + TEXTINFO_LineSpace > TotalHeight)
			{
				if (TextInfo->flags & TEXTFLAG_ForceFit)
				{
					TextInfo->force_fit = true;
					return false;
				}

				return false;	//no room for new line
			}
			else
			{
				//start new line...

				//remove trailing space if still there..
				if (TextInfo->text[TEXTINFO_currentendpoint] == ' ')
				{
					TEXTINFO_currentendpoint--;
					TEXTINFO_currentx -= TrailingSpaceWidth;
				}

				TextInfo->length[TextInfo->num_lines-1] = TEXTINFO_currentx;
				TextInfo->height[TextInfo->num_lines-1] = TEXTINFO_currentheight + TEXTINFO_LineSpace;
				TextInfo->endpoint[TextInfo->num_lines-1] = TEXTINFO_currentendpoint;
				TextInfo->startpoint[TextInfo->num_lines] = start;
				TextInfo->num_lines++;
				*newline = true;

				TEXTINFO_currenty += PreviousHeight + TEXTINFO_LineSpace;
				TEXTINFO_currentx = 0.0F;

				ForceNewLine = false;
			}
		}
	}

	if (!(*newline))	//if no new line was started, take previous height info into account
	{	if (PreviousHeight > TEXTINFO_currentheight)
			TEXTINFO_currentheight = PreviousHeight;
	}

	if (ForceNewLineNext)
	{	ForceNewLine = true;
		end--;
	}

	TEXTINFO_currentendpoint = end;

	TEXTINFO_currentx += WordWidth + TEXTINFO_TextSpace;

	for ( i = 0; i < TextInfo->num_lines; i++ )
		TextInfo->finished[ i ] = false;

	return true;

}


bool DrawTextEditCursor( TEXTINFO *TextInfo, int font )
{
	float xmin, ymin;
	char cursor = '!';
	int16_t lookup;
	BIT_INFO	*	Bit_Ptr;
	BOX_INFO	*	Box_Ptr;
	OFF_INFO	*	Off_Ptr;
	u_int16_t TempPoly;
	u_int8_t i;
	TEXT *t;

	t = (TEXT *)(TextItem->Variable);

	xmin = TextInfo->char1x;
	ymin = TextInfo->text_y_min;

	Bit_Ptr = ( Title_Fonts_Header->Bit_Info + (int16_t)(TextLookup[font][(u_int8_t)cursor]) );
	Off_Ptr = ( Title_Fonts_Header->Off_Info + Bit_Ptr->startbit );
	Box_Ptr = ( Title_Fonts_Header->Box_Info + ( Off_Ptr->box & 0x0fff ) );

	ymin += ( VduScaleY * Box_Ptr->ysize );

	for (i = t->VDU_insert_pos; i < t->insert_pos; i++)
	{
		lookup = TextLookup[font][TextInfo->text[TextInfo->startpoint[0] + i - t->VDU_insert_pos]];

		if (lookup != 0)
		{
			Bit_Ptr = ( Title_Fonts_Header->Bit_Info + lookup );
			Off_Ptr = ( Title_Fonts_Header->Off_Info + Bit_Ptr->startbit );
			Box_Ptr = ( Title_Fonts_Header->Box_Info + ( Off_Ptr->box & 0x0fff ) );

			xmin += VduScaleX * ( Box_Ptr->xsize + TEXTINFO_TextSpace );
		}
	}

	xmin -= (TEXTINFO_TextSpace / 2.0F);

	TempPoly = FindFreeScrPoly();
	if( TempPoly != INDEX_NONE )
	{

		ScrPolys[TempPoly].Type = SCRTYPE_LastAFrame;
		ScrPolys[TempPoly].Flags = SCRFLAG_Nothing;

		ScrPolys[TempPoly].Pos.x = xmin;
		ScrPolys[TempPoly].Pos.y = ymin;
		ScrPolys[TempPoly].R = 255;
		ScrPolys[TempPoly].G = 255;
		ScrPolys[TempPoly].B = 255;
		ScrPolys[TempPoly].Trans = 255;
		ScrPolys[TempPoly].Xscale = VduScaleX;
		ScrPolys[TempPoly].Yscale = VduScaleY;
		ScrPolys[TempPoly].Frame = TextLookup[font][(u_int8_t)cursor];
		ScrPolys[TempPoly].Frm_Info = &Title_Fonts_Header;

		AddScrPolyToTPage( TempPoly, GetTPage( *ScrPolys[ TempPoly ].Frm_Info, 0 ) );

	}
	else
		return false;

	return true;
}

void GetTextPos(TEXTINFO *TextInfo, float *xpos, float *ypos, int line, float totalheight)
{

	float xmin, ymin, xmax, ymax, currentx, currenty;

	currentx = TextInfo->currentx[line];
	currenty = TextInfo->currenty;

	xmin = (TextInfo->xmin + VDUoffsetX) * ModeScaleX;
	xmax = (TextInfo->xmax + VDUoffsetX) * ModeScaleX;
	ymin = (TextInfo->ymin + VDUoffsetY) * ModeScaleY;
	ymax = (TextInfo->ymax + VDUoffsetY) * ModeScaleY;

	//default x, y pos...
	*xpos = (currentx + xmin);

	*ypos = (currenty + ymin + TextInfo->height[0] - TEXTINFO_LineSpace);

	if (TextInfo->flags)
	{

		if (TextInfo->flags & TEXTFLAG_RightX)
			*xpos = (currentx + xmin) + xmax - xmin - TextInfo->length[line];

		if (TextInfo->flags & TEXTFLAG_CentreX)
			*xpos = (xmin + currentx + (int)((float)(xmax - xmin)/2.0F - TextInfo->length[line]/2.0F)) - TEXTINFO_TextSpace * 2.0F;

		if (TextInfo->flags & TEXTFLAG_CentreY)
			*ypos = ((ymax - ymin)/(TextInfo->num_lines + 1)) * (line + 1) + ymin + (TextInfo->height[0] - TEXTINFO_LineSpace) * ((line+1)/(float)(TextInfo->num_lines + 1));

		if (TextInfo->flags & TEXTFLAG_BottomY)
			*ypos = (ymax - totalheight + currenty);

		if (TextInfo->flags & TEXTFLAG_CentreYBunched)
			*ypos = ( TextInfo->height[0] - TEXTINFO_LineSpace + currenty + (ymax - ymin - totalheight) / 2.0F ) + ymin;

	}

}

bool DisplayTextCharacter(TEXTINFO *TextInfo, int line, int pos, int font, float totalheight)
{

	float xpos, ypos, xmin;
	BIT_INFO	*	Bit_Ptr;
	BOX_INFO	*	Box_Ptr;
	OFF_INFO	*	Off_Ptr;
	bool	OKtoProcess;
	u_int16_t TempPoly;


	xmin = (TextInfo->xmin + VDUoffsetX) * ModeScaleX;

	OKtoProcess = false;

	if ((pos != -1) && (pos != -2))
	{	if (TextLookup[font][TextInfo->text[pos]])
			OKtoProcess = true;
	}

	if ((OKtoProcess) || (pos == -1) || (pos == -2))
	{

		GetTextPos(TextInfo, &xpos, &ypos, line, totalheight);

		if (pos == TextInfo->startpoint[line])
		{
			if ( xpos < TextInfo->char1x )
				TextInfo->char1x = xpos;

			if (line == 0)
				TextInfo->text_y_min = ypos - TextInfo->height[line] + TEXTINFO_LineSpace;
			if (line == TextInfo->num_lines - 1)
				TextInfo->text_y_max = ypos;
		}

		switch(pos)
		{
		case -1:
			Bit_Ptr = ( Title_Fonts_Header->Bit_Info + (int16_t)(TextLookup[font][71]) );	// right arrow character
			Off_Ptr = ( Title_Fonts_Header->Off_Info + Bit_Ptr->startbit );
			Box_Ptr = ( Title_Fonts_Header->Box_Info + ( Off_Ptr->box & 0x0fff ) );

			xpos = xmin - Box_Ptr->xsize * VduScaleX - TEXTINFO_TextSpace;

			break;
		case -2:
			break;
		default:
			Bit_Ptr = ( Title_Fonts_Header->Bit_Info + (int16_t)(TextLookup[font][TextInfo->text[pos]]) );
			Off_Ptr = ( Title_Fonts_Header->Off_Info + Bit_Ptr->startbit );
			Box_Ptr = ( Title_Fonts_Header->Box_Info + ( Off_Ptr->box & 0x0fff ) );

			TextInfo->currentx[line] += Box_Ptr->xsize * VduScaleX + TEXTINFO_TextSpace;
			break;
		}

		TempPoly = FindFreeScrPoly();
		if( TempPoly != INDEX_NONE )
		{

			ScrPolys[TempPoly].Type = SCRTYPE_LastAFrame;
			ScrPolys[TempPoly].Flags = SCRFLAG_Nothing;

			ScrPolys[TempPoly].Pos.x = xpos;
			ScrPolys[TempPoly].Pos.y = ypos;
			if (TextInfo->flags & TEXTFLAG_NotImplemented)
			{
				ScrPolys[TempPoly].R = 100;
				ScrPolys[TempPoly].G = 100;
				ScrPolys[TempPoly].B = 100;
			}
			else if (TextInfo->flags & TEXTFLAG_FadeBrightness)
			{
				/* The VDU text fades up when the panel lands: the glyphs are
				 * the green font multiplied by this brightness. */
				u_int8_t brightness = (u_int8_t) ( 255.0F * Title_TextFade );
				ScrPolys[TempPoly].R = brightness;
				ScrPolys[TempPoly].G = brightness;
				ScrPolys[TempPoly].B = brightness;
			}
			else
			{
				ScrPolys[TempPoly].R = 255;
				ScrPolys[TempPoly].G = 255;
				ScrPolys[TempPoly].B = 255;
			}

			ScrPolys[TempPoly].Trans = 255;
			ScrPolys[TempPoly].Xscale = VduScaleX;
			ScrPolys[TempPoly].Yscale = VduScaleY;
			switch (pos)
			{
			case -1:
				ScrPolys[TempPoly].Frame = TextLookup[font][16];
				break;
			case -2:
				ScrPolys[TempPoly].Frame = TextLookup[font]['*'];
				ScrPolys[TempPoly].Type = SCRTYPE_LastAFrame;
				break;
			default:
				ScrPolys[TempPoly].Frame = TextLookup[font][TextInfo->text[pos]];
			}

			ScrPolys[TempPoly].Frm_Info = &Title_Fonts_Header;

			AddScrPolyToTPage( TempPoly, GetTPage( *ScrPolys[ TempPoly ].Frm_Info, 0 ) );

		}
		else
		{
			return false;
		}
	}

	return true;
}

void Print3Dots(TEXTINFO *TextInfo, float totalheight)
{
	int font, i;
	float xpos, ypos, width;
	BIT_INFO	*	Bit_Ptr;
	BOX_INFO	*	Box_Ptr;
	OFF_INFO	*	Off_Ptr;
	u_int16_t TempPoly;

	font = GetScreenFont(TextInfo->font);

	GetTextPos(TextInfo, &xpos, &ypos, TextInfo->num_lines - 1, totalheight);


	Bit_Ptr = ( Title_Fonts_Header->Bit_Info + (int16_t)(TextLookup[font]['.']) );
	Off_Ptr = ( Title_Fonts_Header->Off_Info + Bit_Ptr->startbit );
	Box_Ptr = ( Title_Fonts_Header->Box_Info + ( Off_Ptr->box & 0x0fff ) );

	width = Box_Ptr->xsize;


	for (i = 0; i < 3; i++)
	{
		TempPoly = FindFreeScrPoly();
		if( TempPoly != INDEX_NONE )
		{
			ScrPolys[TempPoly].Type = SCRTYPE_LastAFrame;
			ScrPolys[TempPoly].Flags = SCRFLAG_Nothing;

			ScrPolys[TempPoly].Pos.x = xpos;
			ScrPolys[TempPoly].Pos.y = ypos;
			ScrPolys[TempPoly].R = 255;
			ScrPolys[TempPoly].G = 255;
			ScrPolys[TempPoly].B = 255;
			ScrPolys[TempPoly].Trans = 255;
			ScrPolys[TempPoly].Xscale = VduScaleX;
			ScrPolys[TempPoly].Yscale = VduScaleY;
			ScrPolys[TempPoly].Frame = TextLookup[font]['.'];
			ScrPolys[TempPoly].Type = SCRTYPE_LastAFrame;
			ScrPolys[TempPoly].Frm_Info = &Title_Fonts_Header;
			AddScrPolyToTPage( TempPoly, GetTPage( *ScrPolys[ TempPoly ].Frm_Info, 0 ) );
		}
		else
		{
			Msg("Unable to allocate screen poly\n");
			exit(1);
		}
		xpos += width + TEXTINFO_TextSpace;
	}
}

bool VduFinished( MENU *Menu )
{
	int i, j;
	bool eventsactive = false;
	TITLE_EVENT *Event;

	if ( Menu && ( Menu != CurrentMenu ) )
		return false;

	if ( !TextStackLevel )
		return false;

	for (i=0; i<TextStackLevel; i++)
	{
		for ( j = 0; j < TextStack[i]->num_lines; j++ )
		{
			if ( !TextStack[ i ]->finished[ j ] )
				return false;
		}
	}

	for (Event = Title_Events; Event->TriggeredBy >= 0; Event++)
	{
		switch( Event->Status )
		{
		case TITLE_EVENT_STATUS_IDLE:
			break;
		default:
			eventsactive = true;
		}
	}

	if ( !eventsactive )
		return true;
	else
		return false;
}

void DisplayTextItem (TEXTINFO *TextInfo)
{
	int i, j, font, skip, UpToChar;
	float totalheight = 0.0;
	TEXTINFO TempTextInfo;
	TEXT *t = nullptr;
	bool DoForceFit;

	if (MenuState == MENUSTATE_Text2)
		t = (TEXT *)(TextItem->Variable);

	font = GetScreenFont(TextInfo->font);


	for (i = 0; i < TextInfo->num_lines; i++)
	{
		totalheight += TextInfo->height[i];
	}


	TextInfo->currenty = 0.0F;
	DoForceFit = false;

	for (i=0; i<TextInfo->num_lines; i++)
	{
		TextInfo->currentx[i] = 0.0F;
		skip = TeleTypeSkip;

		while (skip > 0)
		{
			if ((TextInfo->currentchar[i] + TextInfo->startpoint[i]) <= TextInfo->endpoint[i])
			{
				TextInfo->currentchar[i]++;
				NewTextCharDisplayed = true;
			}
			skip--;
		}

		if ( !NewTextCharDisplayed )
			TextInfo->finished[ i ] = true;

		if ( (i == TextInfo->num_lines - 1) && (TextInfo->currentchar[i] - 1 == TextInfo->endpoint[i] - TextInfo->startpoint[i]))
		{
			DoForceFit = true;
		}

		if( TextInfo->flags & TEXTFLAG_Instant)
			UpToChar = TextInfo->endpoint[i] + 1;
		else
			UpToChar = TextInfo->currentchar[i] ;

		for (j=0; j <= UpToChar; j++)
		{
			if ((MenuState == MENUSTATE_Text2) && (t->insert_pos - t->VDU_insert_pos == j))
			{
				if ((TextInfo == TextItem->TextInfo[1]) && CursorTimer > 1.0F)
					DrawTextEditCursor( TextItem->TextInfo[1], font );
			}

			if (j != UpToChar)
			{
				if (TextLookup[font][TextInfo->text[TextInfo->startpoint[i] + j]])
					DisplayTextCharacter(TextInfo, i,TextInfo->startpoint[i] + j, font, totalheight);
			}
		}

		if (i != TextInfo->num_lines - 1)
		{
			TextInfo->currenty += TextInfo->height[i];
		}
	}

	// if a force fit is required and necessary, and we have already printed the last
	// character of the last line...
	if ((TextInfo->flags & TEXTFLAG_ForceFit) && (TextInfo->force_fit) &&
		( DoForceFit ))
	{
		Print3Dots(TextInfo, totalheight);
	}

	TextInfo->currenty = 0.0F;
	TempTextInfo = *TextInfo;


	if (!(TempTextInfo.flags & TEXTFLAG_Instant))
	{
		for (i=0; i<TempTextInfo.num_lines; i++)
		{
			if (TempTextInfo.currentchar[i] <= (TempTextInfo.endpoint[i] - TempTextInfo.startpoint[i]))
			{
				DisplayTextCharacter(&TempTextInfo, i, -2, font, totalheight);
				TextInfo->finished[ i ] = false;
			}

			TempTextInfo.currenty += TempTextInfo.height[i];
		}
	}
}

void GetFinalChars( TEXTINFO *TextInfo, int currentpos, int length)
{
	BIT_INFO	*	Bit_Ptr;
	BOX_INFO	*	Box_Ptr;
	OFF_INFO	*	Off_Ptr;
	int i;
	float width;
	int font;

	font = GetScreenFont(TextInfo->font);

	width = TextInfo->xmax * ModeScaleX - TextInfo->xmin * ModeScaleX;

	for (i = currentpos; i < length; i++)
	{
		Bit_Ptr = ( Title_Fonts_Header->Bit_Info + (int16_t)(TextLookup[font][TextInfo->text[i]]) );	// right arrow character
		Off_Ptr = ( Title_Fonts_Header->Off_Info + Bit_Ptr->startbit );
		Box_Ptr = ( Title_Fonts_Header->Box_Info + ( Off_Ptr->box & 0x0fff ) );


		if (TEXTINFO_currentx + Box_Ptr->xsize + TEXTINFO_TextSpace < width)
		{
			TEXTINFO_currentx += Box_Ptr->xsize + TEXTINFO_TextSpace;
			TEXTINFO_currentendpoint++;
		}else
		break;
	}

	TEXTINFO_currentendpoint--;

}

void PrintTextItem (TEXTINFO *TextInfo)
{
	int StartPos;
	int length;
	u_int8_t *str = nullptr;
	int i;
	bool newline;

	if(TextInfo && TextInfo->text)
		str = TextInfo->text;

	if (!str)
		str = (u_int8_t*)EmptyString;

	length = strlen((char*)str);

	TEXTINFO_currentx = 0.0F;
	TEXTINFO_currenty = 0.0F;
	TEXTINFO_currentheight = 0.0F;
	TextInfo->num_lines = 1;
	TextInfo->char1x = 999.0F;

	StartPos = 0;
	TEXTINFO_currentendpoint = 0;
	TextInfo->startpoint[0] = 0;
	TextInfo->endpoint[0] = 0;
	TextInfo->force_fit = false;

	newline = true;
	ForceNewLine = false;

	if (length == 0)
	{
		TextInfo->num_lines = 0;
		return;	//do nothing if there is no text to process
	}

	for (i=0; i<length; i++)
	{
		if ((str[i] == ' ') || (str[i] == '~') || (i == length - 1))
		{
			if(!FormatTextItem(StartPos, i, TextInfo, &newline))
			{
				if (!(TextInfo->flags & TEXTFLAG_ForceFit))
				{
					DebugPrintf( "FormatTextItem() : returned false\tbounding box for text ( %s ) too small??\n", TextInfo->text );
				}
				else
				{
					// need to find out how many chars of last word will fit...
					GetFinalChars( TextInfo, TEXTINFO_currentendpoint, length);
				}

				break;
			}
			else
				StartPos = i + 1;
		}


	}


	TextInfo->length[TextInfo->num_lines-1] = TEXTINFO_currentx;
	TextInfo->height[TextInfo->num_lines-1] = TEXTINFO_currentheight + TEXTINFO_LineSpace;
	TextInfo->endpoint[TextInfo->num_lines-1] = TEXTINFO_currentendpoint;

	for (i=0; i<TextInfo->num_lines; i++)
	{
		TextInfo->currentchar[i] = 0;
		TextInfo->currentx[i] = 0.0F;
	}

	TextInfo->currenty = 0.0F;

	for (i = 0; i < TextInfo->num_lines; i++)
	{
		TextInfo->currentchar[i] = 0;
		TextInfo->currentx[i] = 0.0F;
		TextInfo->currenty = 0.0F;
	}

}

void ProcessTextItems (void)
{
	int i;
	static float VidTextSfxPause = 0.0F;
	static float theta = 0.0F;
	u_int8_t r, g, b;
	float multiplier;


	for (i = 0; i < MAXHIGHLIGHTITEMS; i++)
	{	HighlightItem[i] = nullptr;
		HighlightStatus[i] = HighlightType::Pulsing;
	}
	CurrentHighlightItem = 0;

	TeleTypeTimer += framelag/(0.05F * 60.0F);
	TeleTypeSkip = (int)floorf((float)TeleTypeTimer);

	TeleTypeTimer -= (float)TeleTypeSkip;

	NewTextCharDisplayed = false;
	for (i=0; i<TextStackLevel; i++)
	{
		if ( ! TextStack[ i ] )
			continue;

		if ((TextStack[i]->flags & TEXTFLAG_Pulse) && (Pulse >= 0.5F))

			PrintTextItem(TextStack[i]);

		if (
			(TextStack[i]->flags & TEXTFLAG_CheckForRefresh) &&
			(strncmp((char*)TextStack[i]->oldtext, (char*)TextStack[i]->text, MAX_TEXT_LENGTH) != 0)
			)
		{
			copy_string( (char*)TextStack[i]->oldtext, sizeof( TextStack[i]->oldtext ), (char*)TextStack[i]->text );
			PrintTextItem(TextStack[i]);
		}

		if (TextStack[i]->highlight)
		{
			HighlightItem[ CurrentHighlightItem ] = TextStack[i];
			HighlightStatus[ CurrentHighlightItem++ ] = TextStack[i]->highlighttype;
		}

		if (DrawTextItemBox && !TextStack[i]->boxdone)
		{
			TextStack[i]->boxdone = true;
			if (!Plot2dBox (TextStack[i]))
				Msg( "Plot2dBox() : failed\n" );
		}

		DisplayTextItem (TextStack[i]);

		// do not do sfx for instant text
		if ( TextStack[i]->flags & TEXTFLAG_Instant )
			NewTextCharDisplayed = false;

	}

	VidTextSfxPause += framelag;

	if ( NewTextCharDisplayed && (VidTextSfxPause > 5.0F) )
	{
		PlaySfx( SFX_VidText, 0.4F );
		VidTextSfxPause = 0.0F;
	}

	if (
		VDU_Ready &&
		((CameraStatus == CAMERA_AtRightVDU) || (CameraStatus == CAMERA_AtLeftVDU)) &&
		((LastMenuItem != CurrentMenuItem))
		)
	{
		LastMenuItem = CurrentMenuItem;
	}

	if (
		 CurrentMenuItem	&&
		 VDU_Ready			&&
		 TextStackLevel		&&
		 CurrentMenuItem->TextInfo[0] &&
		 !(CurrentMenuItem->TextInfo[0]->flags & TEXTFLAG_SuppressHighlight) &&
		 !(CurrentMenuItem->TextInfo[0]->highlight)	// ensures item is not highlighted twice
		)
	{
		HighlightItem[ CurrentHighlightItem ] = CurrentMenuItem->TextInfo[0];
		HighlightStatus[ CurrentHighlightItem++ ] = CurrentMenuItem->TextInfo[0]->highlighttype;
	}

	CursorTimer += framelag/(CursorInterval * 60.0F) * 2.0F;

	if (CursorTimer >= 2.0F)
		CursorTimer -= 2.0F;


	ProcessFlatSliders();

	/******************
	Highlight box
	*******************/

	theta += 360.0F * framelag/(60.0F);
	if (theta > 360.0F)
		theta -= 360.0F;
	multiplier = (float)(SIND(theta) + 1.0F)/2.0F;
	r = (u_int8_t)(64.0F * multiplier);
	b = r;
	g = (u_int8_t)(255.0F * multiplier);

	for (i = 0; i < MAXHIGHLIGHTITEMS; i++)
	{
		if (HighlightItem[i] && VDU_Ready)
		{
			/* A fading item's cursor box fades with its text, so the box
			 * does not sit there at full brightness around dark letters. */
			float fade = ( HighlightItem[i]->flags & TEXTFLAG_FadeBrightness ) ? Title_TextFade : 1.0F;
			switch (HighlightStatus[i])
			{
			case HighlightType::Static:
				DrawHighlightBox(HighlightItem[i], (u_int8_t) ( 64.0F * fade ), 255, (u_int8_t) ( 64.0F * fade ) );
				break;
			default:
				DrawHighlightBox(HighlightItem[i], (u_int8_t) ( r * fade ), (u_int8_t) ( g * fade ), (u_int8_t) ( b * fade ) );
				break;
			}
		}
	}
}


void InitScreenFonts (void)
{

	int i, font, offset, space;

	for (font=0; font<NUMSCREENFONTS; font++)
	{

		switch (font)
		{
		case FONT_512X384_Large:
			offset = 0;
			space = 224;
			break;
		case FONT_512X384_Medium:
			offset = 74;
			space = 223;
			break;
		default:
			offset = 148;
			space = 222;
			break;
		}

		TextLookup[font][0] = 0 + offset;	//ASCII 0 used for cursor

		for (i=1; i<= 15; i++)
			TextLookup[font][i] = 0;

		TextLookup[font][16] = 71 + offset;	//	right arrow
		TextLookup[font][17] = 70 + offset;	// left arrow

		for (i=18; i<=29; i++)
			TextLookup[font][i] = 0;

		TextLookup[font][30] = 72 + offset;	// up arrow
		TextLookup[font][31] = 73 + offset;	// down arrow

		TextLookup[font][32] = space; // space

		for (i=33; i<=37; i++)
			TextLookup[font][i] = i - 32 + offset;	// ! " # $ %

		for (i=38; i<=39; i++)
			TextLookup[font][i] = 0;

		for (i=40; i<=43; i++)
			TextLookup[font][i] = i - 34 + offset;	// ( ) * +

		for (i=45; i<=90; i++)
			TextLookup[font][i] = i - 35 + offset; // - . / 0-9 : ; < = > ? @ A-Z

		for (i=91; i<=96; i++)
			TextLookup[font][i] = 0;

		for (i=97; i<=122; i++)
			TextLookup[font][i] = i - 67 + offset; // a-z

		for (i=123; i<=255; i++)
			TextLookup[font][i] = 0;

		TextLookup[font]['='] = 27 + offset;
		TextLookup[font]['['] = 6 + offset;
		TextLookup[font][']'] = 7 + offset;

		// foreign characters...
		TextLookup[font][(u_int8_t)'\xe0'] = 56 + offset;
		TextLookup[font][(u_int8_t)'\xe0'] = 56 + offset;
		TextLookup[font][(u_int8_t)'\xc0'] = 56 + offset;
		TextLookup[font][(u_int8_t)'\xe1'] = 57 + offset;
		TextLookup[font][(u_int8_t)'\xc1'] = 57 + offset;
		TextLookup[font][(u_int8_t)'\xe4'] = 58 + offset;
		TextLookup[font][(u_int8_t)'\xc4'] = 58 + offset;
		TextLookup[font][(u_int8_t)'\xe8'] = 59 + offset;
		TextLookup[font][(u_int8_t)'\xc8'] = 59 + offset;
		TextLookup[font][(u_int8_t)'\xe9'] = 60 + offset;
		TextLookup[font][(u_int8_t)'\xc9'] = 60 + offset;
		TextLookup[font][(u_int8_t)'\xea'] = 61 + offset;
		TextLookup[font][(u_int8_t)'\xec'] = 62 + offset;
		TextLookup[font][(u_int8_t)'\xf2'] = 63 + offset;
		TextLookup[font][(u_int8_t)'\xd2'] = 63 + offset;
		TextLookup[font][(u_int8_t)'\xf3'] = 64 + offset;
		TextLookup[font][(u_int8_t)'\xd3'] = 64 + offset;
		TextLookup[font][(u_int8_t)'\xf6'] = 65 + offset;
		TextLookup[font][(u_int8_t)'\xd6'] = 65 + offset;
		TextLookup[font][(u_int8_t)'\xf9'] = 66 + offset;
		TextLookup[font][(u_int8_t)'\xd9'] = 66 + offset;
		TextLookup[font][(u_int8_t)'\xfa'] = 67 + offset;
		TextLookup[font][(u_int8_t)'\xda'] = 67 + offset;
		TextLookup[font][(u_int8_t)'\xfc'] = 68 + offset;
		TextLookup[font][(u_int8_t)'\xdc'] = 68 + offset;
		TextLookup[font][(u_int8_t)'\xf1'] = 69 + offset;
		TextLookup[font][(u_int8_t)'\xd1'] = 69 + offset;
		TextLookup[font][(u_int8_t)'\xdf'] = TextLookup[font][(u_int8_t)'B'];

		/*
		  128  Ç ( 199 )  144  É ( 201 )  160  á ( 225 )
		  129  ü ( 252 )  145  æ ( 230 )  161  í ( 237 )
		  130  é ( 233 )  146  Æ ( 198 )  162  ó ( 243 )
		  131  â ( 226 )  147  ô ( 244 )  163  ú ( 250 )
		  132  ä ( 228 )  148  ö ( 246 )  164  ñ ( 241 )
		  133  à ( 224 )  149  ò ( 242 )  165  Ñ ( 209 )
		  134  å ( 229 )  150  û ( 251 )  166  ª ( 170 )
		  135  ç ( 231 )  151  ù ( 249 )  167  º ( 186 )
		  136  ê ( 234 )  152  ÿ ( 255 )  168  ¿ ( 191 )
		  137  ë ( 235 )  153  Ö ( 214 )  169  _ ( 095 )
		  138  è ( 232 )  154  Ü ( 220 )  170  ¬ ( 172 )
		  139  ï ( 239 )  155  ¢ ( 162 )  171  ½ ( 189 )
		  140  î ( 238 )  156  £ ( 163 )  172  ¼ ( 188 )
		  141  ì ( 236 )  157  ¥ ( 165 )  173  ¡ ( 161 )
		  142  Ä ( 196 )  158  P ( 080 )  174  « ( 171 )
		  143  Å ( 197 )  159   ( 131 )  175  » ( 187 )
		*/

		TextLookup[font][1] = 225;	// glowing effect for bike scan

		TextLookup[font]['_'] = space; // underscore prints as space

		switch (font)
		{
		case FONT_512X384_Small:
			TextLookup[font][39] = 228; // apostrophe
			TextLookup[font][96] = 228; // apostrophe
			TextLookup[font][','] = 231; // comma

			TextLookup[font][(u_int8_t)'\xa1'] = 234;
			TextLookup[font][(u_int8_t)'\xbf'] = 237;
			TextLookup[font][(u_int8_t)'\xc7'] = 240;
			TextLookup[font][(u_int8_t)'\xe7'] = 240;

			TextLookup[font][(u_int8_t)'\xe2'] = 243;
			TextLookup[font][(u_int8_t)'\xe5'] = 246;
			TextLookup[font][(u_int8_t)'\xeb'] = 249;
			TextLookup[font][(u_int8_t)'\xef'] = 252;
			TextLookup[font][(u_int8_t)'\xee'] = 255;
			TextLookup[font][(u_int8_t)'\xed'] = 258;
			TextLookup[font][(u_int8_t)'\xcd'] = 258;
			TextLookup[font][(u_int8_t)'\xf4'] = 261;
			TextLookup[font][(u_int8_t)'\xfb'] = 264;
			break;
		case FONT_512X384_Medium:
			TextLookup[font][39] = 227; // apostrophe
			TextLookup[font][96] = 227; // apostrophe
			TextLookup[font][','] = 230; // comma

			TextLookup[font][(u_int8_t)'\xa1'] = 233;
			TextLookup[font][(u_int8_t)'\xbf'] = 236;
			TextLookup[font][(u_int8_t)'\xc7'] = 239;
			TextLookup[font][(u_int8_t)'\xe7'] = 239;

			TextLookup[font][(u_int8_t)'\xe2'] = 242;
			TextLookup[font][(u_int8_t)'\xe5'] = 245;
			TextLookup[font][(u_int8_t)'\xeb'] = 248;
			TextLookup[font][(u_int8_t)'\xef'] = 251;
			TextLookup[font][(u_int8_t)'\xee'] = 254;
			TextLookup[font][(u_int8_t)'\xed'] = 257;
			TextLookup[font][(u_int8_t)'\xcd'] = 257;
			TextLookup[font][(u_int8_t)'\xf4'] = 260;
			TextLookup[font][(u_int8_t)'\xfb'] = 263;
			break;
		case FONT_512X384_Large:
			TextLookup[font][39] = 226; // apostrophe
			TextLookup[font][96] = 226; // apostrophe
			TextLookup[font][','] = 229; // comma

			TextLookup[font][(u_int8_t)'\xa1'] = 232;
			TextLookup[font][(u_int8_t)'\xbf'] = 235;
			TextLookup[font][(u_int8_t)'\xc7'] = 238;
			TextLookup[font][(u_int8_t)'\xe7'] = 238;

			TextLookup[font][(u_int8_t)'\xe2'] = 241;
			TextLookup[font][(u_int8_t)'\xe5'] = 244;
			TextLookup[font][(u_int8_t)'\xeb'] = 247;
			TextLookup[font][(u_int8_t)'\xef'] = 250;
			TextLookup[font][(u_int8_t)'\xee'] = 253;
			TextLookup[font][(u_int8_t)'\xed'] = 256;
			TextLookup[font][(u_int8_t)'\xcd'] = 256;
			TextLookup[font][(u_int8_t)'\xf4'] = 259;
			TextLookup[font][(u_int8_t)'\xfb'] = 262;
			break;
		}
	}
}

/*********************************************************************************************************
end of VDU text routines
*********************************************************************************************************/

void SinPan2(VECTOR ViewFrom, VECTOR ViewTo, VECTOR *CurrentView,
			 VECTOR LookFrom, VECTOR LookTo, VECTOR *CurrentLook, float Time)
{
	float SinTheta, OneMinus, theta;

	theta = Time * 90.0F;

	SinTheta = (float)SIND(theta);
	OneMinus = 1 - SinTheta;

	CurrentView->x = OneMinus * ViewFrom.x + SinTheta * ViewTo.x;
	CurrentView->y = OneMinus * ViewFrom.y + SinTheta * ViewTo.y;
	CurrentView->z = OneMinus * ViewFrom.z + SinTheta * ViewTo.z;

	CurrentLook->x = OneMinus * LookFrom.x + SinTheta * LookTo.x;
	CurrentLook->y = OneMinus * LookFrom.y + SinTheta * LookTo.y;
	CurrentLook->z = OneMinus * LookFrom.z + SinTheta * LookTo.z;

}

void RotateVDU2(float time, float start, float end)
{
	float SinTheta, OneMinus, theta;
	MATRIX Mat_R;

	theta = time * 90.0F;

	SinTheta = (float)SIND(theta);
	OneMinus = 1 - SinTheta;

	VDUrot = OneMinus * start + SinTheta * end;

	// build rotate matrix...
	BuildRotMatrix(0.0F, VDUrot, 0.0F, &Mat_R);

	// rotate vdu...
	Models[BackgroundModel[TITLE_MODEL_VDU]].Mat = Mat_R;
	MatrixTranspose(&Mat_R, &Models[BackgroundModel[TITLE_MODEL_VDU]].InvMat);
}

void RotateBracket(float time, float start, float end)
{
	float SinTheta, OneMinus, theta;
	MATRIX Mat_R;

	theta = time * 90.0F;

	SinTheta = (float)SIND(theta);
	OneMinus = 1 - SinTheta;

	BracketRot = OneMinus * start + SinTheta * end;

	// build rotate matrix...
	BuildRotMatrix(0.0F, BracketRot, 0.0F, &Mat_R);

	// rotate vdu...
	Models[BackgroundModel[TITLE_MODEL_Bracket]].Mat = Mat_R;
	MatrixTranspose(&Mat_R, &Models[BackgroundModel[TITLE_MODEL_Bracket]].InvMat);
}


void DarkenRoomForStart( MENU * /*Menu*/ )
{
	RoomDarkness = 0.0F;
	DarkenRoom2(RoomDarkness);
}

void DarkenRoom2(float darkness)
{
	int model;
	float RoomDim;

	darkness = 1.0F - darkness;

	RoomDim = ((1.0F - darkness) * 0.6F) + 0.4F;	//1 - 0.4

	for (model = 0; model < NumTitleModelsToLoad; model++)
	{
		switch (model)
		{
		case TITLE_MODEL_HoloLight:
			break;	//do not darken HoloLight
		case TITLE_MODEL_MenuTV:
			TintModelVertices( BackgroundModel[model], RoomDim, &MenuTVExcluded);
			break;
		case TITLE_MODEL_MenuTVDummy:
			TintModelVertices( BackgroundModel[model], RoomDim, &MenuTVDummyExcluded);
			break;
		case TITLE_MODEL_VDU:
			TintModelVertices( BackgroundModel[model], RoomDim, &VduScreenExcluded);
			break;
		case TITLE_MODEL_Room:
			TintModelVertices( BackgroundModel[model], RoomDim, &RoomExcluded);
			break;
		default:
			TintModelVertices( BackgroundModel[model], RoomDim, nullptr );
			break;
		}

	}
}

void RotateDiscStack(float theta)
{
	MATRIX Mat_R;
	VECTOR rotpoint, stackoffset;
	int i;
	int modellookup [8] = {10, 0, 1, 2, 3, 4, 5, 6};

	rotpoint.x = stackpos[0].x;
	rotpoint.y = stackpos[0].y + 70.0F;
	rotpoint.z = stackpos[0].z - 60.0F;

	for (i=0; i<8; i++)
	{

		stackoffset.x = stackpos[i].x - rotpoint.x;
		stackoffset.y = stackpos[i].y - rotpoint.y;
		stackoffset.z = stackpos[i].z - rotpoint.z;

		BuildRotMatrix(theta, 0.0F, 0.0F, &Mat_R);

		ApplyMatrix(&Mat_R, &stackoffset, &stackoffset);

		Models[BackgroundModel[modellookup[i]]].Pos.x = rotpoint.x + stackoffset.x;
		Models[BackgroundModel[modellookup[i]]].Pos.y = rotpoint.y + stackoffset.y;
		Models[BackgroundModel[modellookup[i]]].Pos.z = rotpoint.z + stackoffset.z;

		Models[BackgroundModel[TITLE_MODEL_Mtop]].Mat = Mat_R;
		MatrixTranspose(&Mat_R, &Models[BackgroundModel[modellookup[i]]].InvMat);

	}

}

float GetEventCurrentTime(TITLE_EVENT *TitleEvent)
{
	float currenttime;

	if (Title_Timers[TitleEvent->TriggeredBy].CurrentTime >= TitleEvent->EndTime)
		currenttime = 1.0F;
	else
		currenttime = (Title_Timers[TitleEvent->TriggeredBy].CurrentTime - TitleEvent->StartTime) / (TitleEvent->EndTime - TitleEvent->StartTime);

	return currenttime;

}

void LoadBikeChar(MENUITEM *Item)
{
	BIT_INFO	*	Bit_Ptr;
	BOX_INFO	*	Box_Ptr;
	OFF_INFO	*	Off_Ptr;
	int Biker;
	float xmin, xmax, ymin, ymax, newxmax, newymax, xgap, ygap;
	float BikeCharScale = 0.7F;
	FRAME_INFO **header;

	xmin = (Item->x + VDUoffsetX) * ModeScaleX;
	xmax = (Item->xmax + VDUoffsetX) * ModeScaleX;
	ymin = (Item->y + VDUoffsetY) * ModeScaleY;
	ymax = (Item->ymax + VDUoffsetY) * ModeScaleY;

	Biker = SelectedBikeFrame;

	if( Biker < 0 )
	{
		KillBikeCharPic( nullptr );
		return;
	}

	if ((Biker <= 7) && (Biker >= 0))
	{
		header = &Title_Chars1_Header;
	}
	else
	{
		if ((Biker >= 8) && (Biker <= 15))
		{
			header = &Title_Chars2_Header;
			Biker -= 8;
		}
		else
		{
			Msg("Title.c: LoadBikeChar() invalid char no.");
			exit(1);
		}
	}

	if (!LoadGeneralPic(0, 0, 0, 0, header, &Biker, &BikerScrPoly, &BikerDisplayed))
	{
		Msg("Title.c LoadBikeChar() unable to allocate screen poly\n");
		exit(1);
	}

	Bit_Ptr = ( (*ScrPolys[ BikerScrPoly ].Frm_Info)->Bit_Info + (int16_t) ScrPolys[ BikerScrPoly ].Frame );
	Off_Ptr = ( (*ScrPolys[ BikerScrPoly ].Frm_Info)->Off_Info + Bit_Ptr->startbit );
	Box_Ptr = ( (*ScrPolys[ BikerScrPoly ].Frm_Info)->Box_Info + ( Off_Ptr->box & 0x0fff ) );

	newxmax = Box_Ptr->xsize * ModeScaleX * BikeCharScale + xmin;
	newymax = Box_Ptr->ysize * ModeScaleY * BikeCharScale + ymin;

	xgap = (xmax - newxmax) / 2.0F;
	ygap = (ymax - newymax) / 2.0F;

	xmin = xmin + xgap;
	ymin = ymin + ygap;
	xmax = newxmax + xgap;
	ymax = newymax + xgap;

	ScrPolys[BikerScrPoly].x1 = xmin;
	ScrPolys[BikerScrPoly].y1 = ymin;
	ScrPolys[BikerScrPoly].x3 = xmax;
	ScrPolys[BikerScrPoly].y3 = ymax;
}

void KillBikeCharPic( MENU * /*Menu*/ )
{
	if (BikerDisplayed)
	{	KillUsedScrPoly ( BikerScrPoly );
		BikerScrPoly = INDEX_NONE;
		BikerDisplayed = false;
	}
}

void LoadLevelPic(MENUITEM *Item)
{
	float xmin, xmax, ymin, ymax;
	FRAME_INFO **header;
	int frame = 0;

	copy_string( Tloadheader.PlaceHolderFile[ Title_LevelPics_Header->vid_tpage_index ], PLACEHOLDER_FILE_SIZE, MissionTextPics[ NewLevelNum ] );

	if ( !TloadReloadPlaceHolder( &Tloadheader, Title_LevelPics_Header->vid_tpage_index ) )
		return;

	xmin = (Item->x + VDUoffsetX) * ModeScaleX;
	xmax = (Item->xmax + VDUoffsetX) * ModeScaleX;
	ymin = (Item->y + VDUoffsetY) * ModeScaleY;
	ymax = (Item->ymax + VDUoffsetY) * ModeScaleY;

	header = &Title_LevelPics_Header;
	if (!LoadGeneralPic(xmin, ymin, xmax, ymax, header, &frame, &LevelScrPoly, &LevelDisplayed))
	{
		Msg("Title.c LoadLevelPic() unable to allocate screen poly\n");
		exit(1);
	}
}

void LoadSavedGamePic( char *file )
{
	if ( DummyTextureIndex == -1 )
		return;

	copy_string( Tloadheader.PlaceHolderFile[ DummyTextureIndex ], PLACEHOLDER_FILE_SIZE, file );

	if ( !TloadReloadPlaceHolder( &Tloadheader, DummyTextureIndex ) )
		return;

	// display dummy tv
	Models[ BackgroundModel[ TITLE_MODEL_MenuTVDummy ] ].Visible = 1;
	Models[ BackgroundModel[ TITLE_MODEL_MenuTV ] ].Visible = 0;
}


void KillLevelPic( MENU * /*Menu*/ )
{
	if (LevelDisplayed)
	{	KillUsedScrPoly ( LevelScrPoly );
		LevelScrPoly = INDEX_NONE;
		LevelDisplayed = false;
	}
}


bool LoadGeneralPic(float xmin, float ymin, float xmax, float ymax, FRAME_INFO **header, int *frame, u_int16_t *scrpoly, bool *displayed)
{
	if (*displayed)
	{	KillUsedScrPoly ( *scrpoly );
		*scrpoly = INDEX_NONE;
		*displayed = false;
	}

	if (!*displayed)
	{
		*scrpoly = FindFreeScrPoly();
		if( *scrpoly != INDEX_NONE )
		{
			*displayed = true;

			ScrPolys[*scrpoly].Type = SCRTYPE_Normal;
			ScrPolys[*scrpoly].Flags = SCRFLAG_UseCoords;
			ScrPolys[*scrpoly].R = 255;
			ScrPolys[*scrpoly].G = 255;
			ScrPolys[*scrpoly].B = 255;
			ScrPolys[*scrpoly].Trans = 255;
			ScrPolys[ *scrpoly ].Frm_Info = header;

			AddScrPolyToTPage( *scrpoly, GetTPage( *ScrPolys[ *scrpoly ].Frm_Info, 0 ) );

			ScrPolys[*scrpoly].Xscale = 1.0F;
			ScrPolys[*scrpoly].Yscale = 1.0F;
		}
		else
			return false;
	}

	ScrPolys[*scrpoly].x1 = xmin;
	ScrPolys[*scrpoly].y1 = ymin;
	ScrPolys[*scrpoly].x3 = xmax;
	ScrPolys[*scrpoly].y3 = ymax;
	ScrPolys[ *scrpoly ].Frame = (float)*frame;

	return true;
}

void KillBikeChar(MENU *Menu)
{
	if (BikerDisplayed)
	{	KillUsedScrPoly( BikerScrPoly );
		BikerScrPoly = INDEX_NONE;
		BikerDisplayed = false;
	}

	InitBikeList( Menu );
}

void InitEventGeneralPan(TITLE_EVENT * /*TitleEvent*/)
{
	OldLookPos = Look;
	OldViewPos = View;

	ResetAllEvents();

	PlaySfx( SFX_TitlePan, 0.7F );
}

void InitEventDiscPan(TITLE_EVENT * /*TitleEvent*/)
{
}

void EventDiscPan(TITLE_EVENT *TitleEvent)
{
	float currenttime;

	currenttime = GetEventCurrentTime(TitleEvent);

	SinPan2(OldLookPos, DiscLookPos ,&Look, OldViewPos, DiscViewPos, &View, currenttime);
}

void ExitEventDiscPanFromRight(TITLE_EVENT * /*TitleEvent*/)
{
	OldSelectedBike = -1;
}

void InitEventRightVDUPan(TITLE_EVENT * /*TitleEvent*/)
{
	MATRIX Mat_R;

	if (!CompareVectors(Models[BackgroundModel[TITLE_MODEL_VDU]].Pos, RightVDU.Pos))
	{
		Models[BackgroundModel[TITLE_MODEL_VDU]].Pos = RightVDU.Pos;
		Models[BackgroundModel[TITLE_MODEL_Bracket]].Pos = RightVDU.BracketPos;
		VDUrot = RightVDU.StartRot;
		BracketRot = RightVDU.BracketStartRot;

		BuildRotMatrix(0.0F, BracketRot, 0.0F, &Mat_R);

		Models[BackgroundModel[TITLE_MODEL_Bracket]].Mat = Mat_R;
		MatrixTranspose(&Mat_R, &Models[BackgroundModel[TITLE_MODEL_Bracket]].InvMat);

		// build rotate matrix...
		BuildRotMatrix(0.0F, VDUrot, 0.0F, &Mat_R);

		// rotate vdu...
		Models[BackgroundModel[TITLE_MODEL_VDU]].Mat = Mat_R;
		MatrixTranspose(&Mat_R, &Models[BackgroundModel[TITLE_MODEL_VDU]].InvMat);

	}
}

void EventRightVDUPan(TITLE_EVENT *TitleEvent)
{
	float currenttime;

	currenttime = GetEventCurrentTime(TitleEvent);

	SinPan2(OldLookPos, RightVDU.Look ,&Look, OldViewPos, RightVDU.View, &View, currenttime);
}

void ExitEventVDUPan(TITLE_EVENT * /*TitleEvent*/)
{
	ProcessVduItems( CurrentMenu );
	VDU_Ready = true;
}

void InitEventLeftVDUPan(TITLE_EVENT * /*TitleEvent*/)
{
	MATRIX Mat_R;

	if (!CompareVectors(Models[BackgroundModel[TITLE_MODEL_VDU]].Pos, LeftVDU.Pos))
	{
		Models[BackgroundModel[TITLE_MODEL_VDU]].Pos = LeftVDU.Pos;
		Models[BackgroundModel[TITLE_MODEL_Bracket]].Pos = LeftVDU.BracketPos;
		VDUrot = LeftVDU.StartRot;

		BracketRot = RightVDU.BracketStartRot;

		BuildRotMatrix(0.0F, BracketRot, 0.0F, &Mat_R);

		Models[BackgroundModel[TITLE_MODEL_Bracket]].Mat = Mat_R;
		MatrixTranspose(&Mat_R, &Models[BackgroundModel[TITLE_MODEL_Bracket]].InvMat);

		// build rotate matrix...
		BuildRotMatrix(0.0F, VDUrot, 0.0F, &Mat_R);

		// rotate vdu...
		Models[BackgroundModel[TITLE_MODEL_VDU]].Mat = Mat_R;
		MatrixTranspose(&Mat_R, &Models[BackgroundModel[TITLE_MODEL_VDU]].InvMat);
	}
}

void EventLeftVDUPan(TITLE_EVENT *TitleEvent)
{
	float currenttime;

	currenttime = GetEventCurrentTime(TitleEvent);

	SinPan2(OldLookPos, LeftVDU.Look ,&Look, OldViewPos, LeftVDU.View, &View, currenttime);
}


void InitEventRotateOutRightVDU(TITLE_EVENT * /*TitleEvent*/)
{
	OldVDUrot = VDUrot;
	OldBracketRot = BracketRot;
}

void EventRotateOutRightVDU(TITLE_EVENT *TitleEvent)
{
	float currenttime;

	currenttime = GetEventCurrentTime(TitleEvent);

	RotateVDU2(currenttime, OldVDUrot, RightVDU.EndRot);
	RotateBracket(currenttime, OldBracketRot, RightVDU.BracketEndRot);

}

void ExitEventRotateOutVDU(TITLE_EVENT * /*TitleEvent*/)
{
	PlaySfx( SFX_VduOn, 0.8F );
}

void InitEventRotateInRightVDU(TITLE_EVENT * /*TitleEvent*/)
{
	OldVDUrot = VDUrot;
	OldBracketRot = BracketRot;

	PlaySfx( SFX_VduOff, 0.8F );

}

void EventRotateInRightVDU(TITLE_EVENT *TitleEvent)
{
	float currenttime;

	currenttime = GetEventCurrentTime(TitleEvent);

	RotateVDU2(currenttime, OldVDUrot, RightVDU.StartRot);
	RotateBracket(currenttime, OldBracketRot, RightVDU.BracketEndRot);
}

void InitEventRotateOutLeftVDU(TITLE_EVENT * /*TitleEvent*/)
{
	OldVDUrot = VDUrot;
	OldBracketRot = BracketRot;
}

void EventRotateOutLeftVDU(TITLE_EVENT *TitleEvent)
{
	float currenttime;

	currenttime = GetEventCurrentTime(TitleEvent);

	RotateVDU2(currenttime, OldVDUrot, LeftVDU.EndRot);
	RotateBracket(currenttime, OldBracketRot, LeftVDU.BracketEndRot);
}

void InitEventRotateInLeftVDU(TITLE_EVENT * /*TitleEvent*/)
{
	OldVDUrot = VDUrot;
	OldBracketRot = BracketRot;

	PlaySfx( SFX_VduOff, 0.8F );
}

void EventRotateInLeftVDU(TITLE_EVENT *TitleEvent)
{
	float currenttime;

	currenttime = GetEventCurrentTime(TitleEvent);

	RotateVDU2(currenttime, OldVDUrot, LeftVDU.StartRot);
	RotateBracket(currenttime, OldBracketRot, LeftVDU.BracketStartRot);
}


void InitEventDarkenRoom(TITLE_EVENT * /*TitleEvent*/)
{
	OldRoomDarkness = RoomDarkness;
}
void EventDarkenRoom(TITLE_EVENT *TitleEvent)
{
	float currenttime;

	currenttime = GetEventCurrentTime(TitleEvent);

	currenttime = 1.0F - currenttime;

	RoomDarkness = OldRoomDarkness * currenttime;

	DarkenRoom2(RoomDarkness);

}

void InitEventLightenRoom(TITLE_EVENT * /*TitleEvent*/)
{
	OldRoomDarkness = RoomDarkness;
}
void EventLightenRoom(TITLE_EVENT *TitleEvent)
{
	float currenttime;

	currenttime = GetEventCurrentTime(TitleEvent);

	RoomDarkness = ((1.0F - OldRoomDarkness) * currenttime) + OldRoomDarkness;

	DarkenRoom2(RoomDarkness);
}

void InitEventFadeOnHoloLight(TITLE_EVENT * /*TitleEvent*/)
{
	OldHoloLightBrightness = HoloLightBrightness;
	Models[BackgroundModel[TITLE_MODEL_HoloLight]].Visible = 1;
}

void TriggerBikeSpeech( TITLE_EVENT * /*TitleEvent*/ )
{
	static u_int32_t CurrentSpeechID = 0;

	if( MyGameStatus != STATUS_Title )
		return;

	if ( CurrentSpeechID )
		StopSfx( CurrentSpeechID );

	CurrentSpeechID = PlaySfx( SFX_BIKER_EX, 1.0F );
}

void FadeHoloLight(float Brightness )
{
	TintModelVertices( BackgroundModel[TITLE_MODEL_HoloLight], Brightness, nullptr );
}

void EventFadeOnHoloLight(TITLE_EVENT *TitleEvent)
{
	float currenttime;

	currenttime = GetEventCurrentTime(TitleEvent);

	HoloLightBrightness = ((1.0F - OldHoloLightBrightness) * currenttime) + OldHoloLightBrightness;

	FadeHoloLight(HoloLightBrightness);
}

void ExitEventFadeOffHoloLight(TITLE_EVENT * /*TitleEvent*/)
{
}

void InitEventFadeOffHoloLight(TITLE_EVENT * /*TitleEvent*/)
{
	OldHoloLightBrightness = HoloLightBrightness;
	Models[BackgroundModel[TITLE_MODEL_HoloLight]].Visible = 0;
}

void EventFadeOffHoloLight(TITLE_EVENT *TitleEvent)
{
	float currenttime;

	currenttime = GetEventCurrentTime(TitleEvent);

	currenttime = 1.0F - currenttime;

	HoloLightBrightness = OldHoloLightBrightness * currenttime;

	FadeHoloLight(HoloLightBrightness);
}

void InitEventRaiseHoloPad(TITLE_EVENT * /*TitleEvent*/)
{
	OldHoloPadHeight = Models[BackgroundModel[TITLE_MODEL_Holopad]].Pos.y;
}

void EventRaiseHoloPad(TITLE_EVENT *TitleEvent)
{
	float currenttime, raiseby;

	currenttime = GetEventCurrentTime(TitleEvent);

	raiseby = ((Holopad.y - OldHoloPadHeight) * currenttime) + OldHoloPadHeight;

	Models[BackgroundModel[TITLE_MODEL_Holopad]].Pos.y = raiseby;


}

void ExitEventRaiseHolopad(TITLE_EVENT * /*TitleEvent*/)
{
}

void InitEventLowerHoloPad(TITLE_EVENT * /*TitleEvent*/)
{
	OldHoloPadHeight = Models[BackgroundModel[TITLE_MODEL_Holopad]].Pos.y;
	HolopadJudderReq = true;
}

void EventLowerHoloPad(TITLE_EVENT *TitleEvent)
{
	float currenttime, raiseby;

	currenttime = GetEventCurrentTime(TitleEvent);

	currenttime = 1.0F - currenttime;

	raiseby = (currenttime * (OldHoloPadHeight - (Holopad.y - HolopadRange) ) ) + (Holopad.y - HolopadRange);

	Models[BackgroundModel[TITLE_MODEL_Holopad]].Pos.y = raiseby;
}

void InitEventJudderHoloPad(TITLE_EVENT * /*TitleEvent*/)
{
}

void EventJudderHoloPad(TITLE_EVENT *TitleEvent)
{
	float currenttime;


	if (HolopadJudderReq)
	{
		currenttime = GetEventCurrentTime(TitleEvent);

		if (currenttime <= 0.2F)
			Models[BackgroundModel[TITLE_MODEL_Holopad]].Pos.y = Holopad.y - 0.8F;

		if ((currenttime > 0.2F) && (currenttime <= 0.4F))
			Models[BackgroundModel[TITLE_MODEL_Holopad]].Pos.y = Holopad.y + 0.6F;

		if ((currenttime > 0.4F) && (currenttime <= 0.6F))
			Models[BackgroundModel[TITLE_MODEL_Holopad]].Pos.y = Holopad.y - 0.4F;

		if ((currenttime > 0.6F) && (currenttime <= 0.8F))
			Models[BackgroundModel[TITLE_MODEL_Holopad]].Pos.y = Holopad.y + 0.2F;

		if (currenttime > 0.8F)
			Models[BackgroundModel[TITLE_MODEL_Holopad]].Pos.y = Holopad.y;
	}

}

void ExitEventJudderHoloPad(TITLE_EVENT * /*TitleEvent*/)
{
	HolopadJudderReq = false;
}


void InitEventDiscPanFromRightInit(TITLE_EVENT * /*TitleEvent*/)
{
}

void EventDiscPanInit(TITLE_EVENT *TitleEvent)
{
	float currenttime;

	currenttime = GetEventCurrentTime(TitleEvent);

	SinPan2(OldLookPos, DiscLookPos ,&Look, OldViewPos, DiscViewPos, &View, currenttime);
}

void InitEventLowerStack( TITLE_EVENT * /*TitleEvent*/ )
{
	PlaySfx( SFX_StackDown, 1.0F );
}

void EventLowerStack(TITLE_EVENT *TitleEvent)
{
	float currenttime;

	currenttime = GetEventCurrentTime(TitleEvent);

	currenttime = 1.0F - currenttime;

	currenttime = (float)SIND(currenttime * 90.0F);

	RotateDiscStack (currenttime * MaxStackTheta);

}

void ExitEventLowerStack(TITLE_EVENT * /*TitleEvent*/)
{
}

void InitEventJudderStack(TITLE_EVENT * /*TitleEvent*/)
{
	StackJudderNum = 0;
	StackRotAmount = 0.0F;
	OldStackRotAmount = 0.0F;
}

void EventJudderStack(TITLE_EVENT *TitleEvent)
{
	int i;
	float currenttime, ReqRotAmount;
	float RotLookup[5] = {-2.0F, 2.0F, -1.0F, 1.0F, 0.0F};
	float start, end;

	currenttime = GetEventCurrentTime(TitleEvent);

	for (i=0; i<5; i++)
	{
		if ( (currenttime > (0.2F * (i + 1))) && (StackJudderNum == i))
		{
			OldStackRotAmount = StackRotAmount;
			StackJudderNum++;
		}
	}

	ReqRotAmount = RotLookup[StackJudderNum];

	start = 0.2F * StackJudderNum;
	end = 0.2F * (StackJudderNum + 1);

	currenttime = (currenttime - start) / (end - start);

	currenttime = (float)SIND(currenttime * 90.0F);

	StackRotAmount = ((ReqRotAmount - OldStackRotAmount) * currenttime) + OldStackRotAmount;

	RotateDiscStack(StackRotAmount);
}

void ExitEventDiscPanInit( TITLE_EVENT * /*TitleEvent*/ )
{
}

void InitEventExpandBike(TITLE_EVENT * /*TitleEvent*/)
{
	ShowHoloModel( HoloModelLookup[ BikeList.selected_item ] );
}

void InitEventExpandCrystal(TITLE_EVENT * /*TitleEvent*/)
{
	ShowHoloModel( TITLE_MODEL_Crystal );
}

void InitEventShrinkBike(TITLE_EVENT * /*TitleEvent*/)
{

	ShowHoloModel( INDEX_NONE );
}

void InitStartDiscPanTimer (TITLE_EVENT_TIMER *TitleEventTimer)
{
	CameraStatus = CAMERA_AtDiscs;
	InitEventGeneralPan(nullptr);

	TitleEventTimer->Status = TITLE_EVENT_TIMER_ACTIVE;
	TitleEventTimer->CurrentTime = 0.0F;
}

void InitGeneralTimer( TITLE_EVENT_TIMER *TitleEventTimer )
{
	TitleEventTimer->Status = TITLE_EVENT_TIMER_ACTIVE;
	TitleEventTimer->CurrentTime = 0.0F;
}

void InitRightDiscPanTimer(TITLE_EVENT_TIMER *TitleEventTimer)
{
	CameraStatus = CAMERA_AtDiscs;
	InitEventGeneralPan(nullptr);

	TitleEventTimer->Status = TITLE_EVENT_TIMER_ACTIVE;
	TitleEventTimer->CurrentTime = 0.0F;

}

void InitLeftDiscPanTimer (TITLE_EVENT_TIMER *TitleEventTimer)
{
	CameraStatus = CAMERA_AtDiscs;
	InitEventGeneralPan(nullptr);

	TitleEventTimer->Status = TITLE_EVENT_TIMER_ACTIVE;
	TitleEventTimer->CurrentTime = 0.0F;
}

void InitRightVDUPanTimer (TITLE_EVENT_TIMER *TitleEventTimer)
{
	CameraStatus = CAMERA_AtRightVDU;
	InitEventGeneralPan(nullptr);
	VDU_Ready = false;

	TitleEventTimer->Status = TITLE_EVENT_TIMER_ACTIVE;
	TitleEventTimer->CurrentTime = 0.0F;
}

void InitLeftVDUPanTimer (TITLE_EVENT_TIMER *TitleEventTimer)
{
	CameraStatus = CAMERA_AtLeftVDU;
	InitEventGeneralPan(nullptr);
	VDU_Ready = false;

	TitleEventTimer->Status = TITLE_EVENT_TIMER_ACTIVE;
	TitleEventTimer->CurrentTime = 0.0F;
}

void InitVisualsTimer (TITLE_EVENT_TIMER *TitleEventTimer)
{
	CameraStatus = CAMERA_AtRightVDU;
	InitEventGeneralPan(nullptr);
	VDU_Ready = false;
	PlaySfx( SFX_TitlePan, 1.0F );

	TitleEventTimer->Status = TITLE_EVENT_TIMER_ACTIVE;
	TitleEventTimer->CurrentTime = 0.0F;
}

void ChooseDiscTimer (TITLE_EVENT_TIMER *TitleEventTimer)
{
	switch (OldMenuStatus)
	{
	case TITLE_TIMER_NULL:
		InitStartDiscPanTimer(&Title_Timers[TITLE_TIMER_PanToDiscsInit]);
		break;
	case TITLE_TIMER_PanToRightVDU:
		InitRightDiscPanTimer(&Title_Timers[TITLE_TIMER_PanToDiscsFromRight]);
		break;
	case TITLE_TIMER_PanToLeftVDU:
		InitLeftDiscPanTimer(&Title_Timers[TITLE_TIMER_PanToDiscsFromLeft]);
		break;
	case TITLE_TIMER_Visuals:
		InitStartDiscPanTimer(&Title_Timers[TITLE_TIMER_PanToDiscsFromVisuals]);
		break;
	case TITLE_TIMER_NormalPanToRightVDU:
		InitStartDiscPanTimer(&Title_Timers[TITLE_TIMER_NormalPanToDiscsFromRight]);
		break;
	default:
		InitStartDiscPanTimer(&Title_Timers[TITLE_TIMER_PanToDiscsInit]);
		break;
	}

	TitleEventTimer->Status = TITLE_EVENT_TIMER_AWAITINGRESET;
}

void ResetAllEvents(void)
{
	TITLE_EVENT *Event;
	TITLE_EVENT_TIMER *Timer;

	for (Event = Title_Events; Event->TriggeredBy >= 0; Event++)
	{
		if ((Event->Status == TITLE_EVENT_STATUS_ACTIVE) || (Event->Status == TITLE_EVENT_STATUS_FINISHED))
		{
			if (Event->ExitFunc)
				Event->ExitFunc(Event);

			Event->Status = TITLE_EVENT_STATUS_IDLE;
		}
	}

	for (Timer = Title_Timers; Timer->Interval >= 0; Timer++)
	{
		Timer->Status = TITLE_EVENT_TIMER_IDLE;
	}

}


void ProcessEvents(void)
{

	TITLE_EVENT *Event;
	TITLE_EVENT_TIMER Timer;

	for (Event = Title_Events; Event->TriggeredBy >= 0; Event++)
	{
		Timer = Title_Timers[Event->TriggeredBy];

		if (Event->Status == TITLE_EVENT_STATUS_IDLE)
		{
			if ((Timer.Status == TITLE_EVENT_TIMER_ACTIVE) || (Timer.Status == TITLE_EVENT_TIMER_FINISHED))
			{
				if (Timer.CurrentTime >= Event->StartTime)
				{
					if (Event->InitFunc)
						Event->InitFunc (Event);

					Event->Status = TITLE_EVENT_STATUS_ACTIVE;
				}
			}
		}

		if (Event->Status == TITLE_EVENT_STATUS_ACTIVE)
		{
			if (Event->ProcessFunc)
				Event->ProcessFunc (Event);		// if timer is > than end time, process fn will take timer as exactly end time
			if (Timer.CurrentTime >= Event->EndTime)
			{
				if (Event->ExitFunc)
					Event->ExitFunc (Event);
				Event->Status = TITLE_EVENT_STATUS_FINISHED;
			}
		}

		if (Event->Status == TITLE_EVENT_STATUS_FINISHED)
		{
			if (Timer.Status == TITLE_EVENT_TIMER_FINISHED)
			{
				Event->Status = TITLE_EVENT_STATUS_IDLE;
			}
		}

	}

}

void ProcessTimers(void)
{
	TITLE_EVENT_TIMER *Timer;

	// ignore first few framelags - they are invariably huge
	if ( FramesIgnored < 3 )
	{
		FramesIgnored++;
		return;
	}

	for (Timer = Title_Timers; Timer->Interval >= 0; Timer++)
	{
		switch (Timer->Status)
		{
		case TITLE_EVENT_TIMER_ACTIVE:
			Timer->CurrentTime += framelag/(Timer->Interval * 60.0F);
			if (Timer->CurrentTime >= 1.0F)
				Timer->Status = TITLE_EVENT_TIMER_FINISHED;
			break;
		case TITLE_EVENT_TIMER_FINISHED:
			Timer->Status = TITLE_EVENT_TIMER_AWAITINGRESET;

		}
	}
}

void DrawHighlightBox(TEXTINFO *TextInfo, u_int8_t r, u_int8_t g, u_int8_t b)
{
	float xmin, ymin, xmax, ymax, widthX, widthY, height, length, actuallength;
	int i;

	if(!TextInfo)return;

	GetScreenFont(TextInfo->font);	// sets the text spacing globals

	widthX = (float)ceilf(ModeScaleX);
	widthY = (float)ceilf(ModeScaleY);

	height = 0.0F;
	length = 0.0F;
	actuallength = 0.0F;
	for (i = 0; i < TextInfo->num_lines; i++)
	{
		height += TextInfo->height[i];

		if (TextInfo->currentx[i] > length)
			length = TextInfo->currentx[i];

		if (TextInfo->length[i] > actuallength)
			actuallength = TextInfo->length[i];
	}

	length += 2.0F * ModeScaleX;
	if (length > actuallength)
		length = actuallength;

	xmin = TextInfo->char1x - widthX;
	xmax = xmin + length + widthX * 2.0F;
	ymin = TextInfo->text_y_min - widthY;
	ymax = TextInfo->text_y_max + widthY;

	PlotHighlightPoly (xmin, ymin - widthY, xmax, ymin, r, g, b); //top
	PlotHighlightPoly (xmin, ymax, xmax, ymax + widthY, r, g, b); //bottom
	PlotHighlightPoly (xmin - widthX, ymin - widthY, xmin, ymax + widthY, r, g, b); //left

	if (actuallength == length)
		PlotHighlightPoly (xmax, ymin - widthY, xmax + widthX, ymax + widthY, r, g, b); //right
}

u_int16_t PlotHighlightPoly (float xmin, float ymin, float xmax, float ymax, u_int8_t r, u_int8_t g, u_int8_t b)
{
	u_int16_t poly;

	poly =FindFreeScrPoly();

	ScrPolys[poly].Flags = SCRFLAG_UseCoords;
	ScrPolys[poly].Type = SCRTYPE_LastAFrame;
	ScrPolys[poly].Frm_Info = nullptr;
	ScrPolys[poly].Frame = 238.0F;
	ScrPolys[poly].x1 = xmin;
	ScrPolys[poly].y1 = ymin;
	ScrPolys[poly].x3 = xmax;
	ScrPolys[poly].y3 = ymax;

	ScrPolys[poly].Col1.R = r;
	ScrPolys[poly].Col1.G = g;
	ScrPolys[poly].Col1.B = b;
	ScrPolys[poly].Col1.Trans = 255;
	ScrPolys[poly].Col2.R = r;
	ScrPolys[poly].Col2.G = g;
	ScrPolys[poly].Col2.B = b;
	ScrPolys[poly].Col2.Trans = 255;
	ScrPolys[poly].Col3.R = r;
	ScrPolys[poly].Col3.G = g;
	ScrPolys[poly].Col3.B = b;
	ScrPolys[poly].Col3.Trans = 255;
	ScrPolys[poly].Col4.R = r;
	ScrPolys[poly].Col4.G = g;
	ScrPolys[poly].Col4.B = b;
	ScrPolys[poly].Col4.Trans = 255;

	AddScrPolyToTPage( poly, GetTPage( nullptr, 0 ) );

	return poly;
}

void SelectConnectionToStart (MENUITEM * /*Item*/)
{
	MenuState = MENUSTATE_Select;
}

void SelectConnectionToJoin (MENUITEM *Item)
{
	// a game in the list has been selected
	if( Item && Item->Value )
	{
		int index = 0;
		// find the selected game
		char * game_name = (char*)Item->Value;
		index = games_index_at( game_name );
		if( index )
		{
			// update the host settings
			copy_string( TCPAddress.text, sizeof( TCPAddress.text ), games_ip_at(index) );
			copy_string( host_port_str.text, sizeof( host_port_str.text ), games_port_at(index) );
		}
		// game was not found
		else
		{
			return;
		}
	}
	// go to the join screen
	MenuChange ( &MENU_ITEM_JoinMultiplayer );
}


void UpdateSessions ( int * /*dummy*/ )
{
	GetPlayersInCurrentSession ( nullptr );
}

void GetInitialPlayers ( MENU * /*menu*/ )
{
	NumOfPlayersSlider.oldvalue = -1;
	PlayersList.display_items = 16;
	GetPlayersInCurrentSession ( nullptr );
	InitTitleMessaging();
}

void SendTitleMessage(MENUITEM *Item)
{
	TEXT *text;
	TEXTMSG TextMsg;

	text = (TEXT *)Item->Variable;

	copy_string( MacroText4.text, sizeof( MacroText4.text ), text->text );
	SendGameMessage(MSG_TEXTMSG, 0, 0, TEXTMSGTYPE_TitleMessage, 0);

	copy_string ( &TextMsg.Text[0], sizeof( TextMsg.Text ), &MacroText4.text[0] );
	TextMsg.WhoIAm = WhoIAm;
	AddTitleMessage(&TextMsg);

	TextClear( &TitlePlayerMessage );
	GetVduTextFormattingInfo ( &TitlePlayerMessage );
}

void AddTitleMessage(TEXTMSG *TextMsg)
{

	if (TotalTitleMsgs != MAX_TITLE_MSGS)
	{
		char * name = (WhoIAm == TextMsg->WhoIAm) ? biker_name : Names[TextMsg->WhoIAm];
		format_display_text( TitleMsgQue[TitleMsgQueStart].text, MAX_TITLE_MSG_SIZE,
			"%s: %s", name, &TextMsg->Text[0] );
		TitleMsgQue[TitleMsgQueStart].timer = MAX_TITLE_MSG_TIME;
		TitleMsgQueStart++;
		TotalTitleMsgs++;
		if (TitleMsgQueStart == MAX_TITLE_MSGS)
			TitleMsgQueStart = 0;
	}
}

void GetTitleMessage(void)
{
	MENUITEM *Item;
	TEXTINFO dummytext;
	int i, j;

	TitleMessageTimer -= framelag;
	if (TitleMessageTimer < 0.0F)
	{
		TitleMessageTimer = 0.0F;
		if (TotalTitleMsgs > 0)
		{
			dummytext.xmin = 5;
			dummytext.ymin = 0;
			dummytext.xmax = 200;
			dummytext.ymax = 16;
			dummytext.font = FONT_Small;
			dummytext.flags = TEXTFLAG_ForceFit;
			dummytext.num_lines = 0;
			dummytext.boxdone = false;
			dummytext.num_pointers_to_free = 0;
			dummytext.force_fit = false;
			dummytext.text = (u_int8_t*)&TitleMsgQue[TitleMsgQueEnd].text[0];
			PrintTextItem( &dummytext );

			for (i = 0; i < dummytext.num_lines; i++)
			{

				j = TITLE_TEXT_MSGS_STORED;
				while (--j)
				{
					copy_string( TitleMessage[j], sizeof( TitleMessage[j] ), TitleMessage[j - 1] );
				}

				// this line is characters startpoint..endpoint of the message
				size_t line = dummytext.endpoint[i] - dummytext.startpoint[i] + 2;	// with its NUL
				if( line > sizeof( TitleMessage[0] ) )
					line = sizeof( TitleMessage[0] );
				copy_string( TitleMessage[0], line, (char*)&dummytext.text[dummytext.startpoint[i]] );
			}
			TitleMsgQueEnd++;
			TitleMessageTimer = MAX_TITLE_MSG_TIME;

			TotalTitleMsgs--;
			if (TitleMsgQueEnd == MAX_TITLE_MSGS)
				TitleMsgQueEnd = 0;

			for( Item = CurrentMenu->Item ; Item->x >= 0 ; Item++ )
			{
				if (Item->Variable)
				{
					for (i = 0; i < MAX_TITLE_MSG_TIME; i++)
					{
						if (Item->Variable == TitleMessage[i])
							PrintTextItem(Item->TextInfo[0]);
					}
				}
			}
		}
	}
}

// type - whether or not to execute exit/entry functions of menus passed through
// NewMenu - new menu to go into after stepping back (can be NULL)
void PrintErrorMessage (const char * ErrorStr, int BackBy, MENU *NewMenu, int type)
{
	MENUITEM ChangeItem;

	MenuState = MENUSTATE_Select;

	// make sure message will be displayed on VDU...
	if ((CameraStatus != CAMERA_AtLeftVDU) && (CameraStatus != CAMERA_AtRightVDU))
		MENU_NEW_Error.MenuStatus = TITLE_TIMER_NormalPanToRightVDU;
	else
		MENU_NEW_Error.MenuStatus = CurrentMenu->MenuStatus;

	copy_string (ErrorMessage, sizeof( ErrorMessage ), ErrorStr);
	if ( type & ERROR_QUIT )
		ErrorMoveBackBy = -1;
	else
		ErrorMoveBackBy = BackBy;

	ErrorNewMenu = NewMenu;

	IgnoreMenuFuncs = true;

	ChangeItem.Value = &MENU_NEW_Error;
	MenuChange( &ChangeItem );
}

void MenuItemBackFromError ( MENUITEM * /*Item*/ )
{
	MENUITEM ChangeItem;
	int i;

	if ( ErrorMoveBackBy < 0 )
	{
		LastMenu = CurrentMenu;
		VduClear();
		MyGameStatus = STATUS_QuittingFromTitles;
		return;
	}

	MenuBack();
	CheckMenuTimer();
	for (i = 0; i < ErrorMoveBackBy; i++)
	{
		if ( CurrentMenu != &MENU_Start )
		{
			MenuBack();
			CheckMenuTimer();
		}
	}

	if (ErrorNewMenu)
	{
		ChangeItem.Value = ErrorNewMenu;
		MenuChange( &ChangeItem );
	}

	IgnoreMenuFuncs = false;


}

void SelectConfigureAxisMenu ( MENUITEM * /*Item*/ )
{
	if ( !strcasecmp( (char*)JoystickList.item[ JoystickList.selected_item ], "Spacetec SpaceOrb 360" )
		&& !SpaceOrbSetup )
	{
		// do not allow axis setup
		PrintErrorMessage (LT_SpaceOrb/*"You must use spaceware to set up the spaceball axis"*/, 0, nullptr, ERROR_DONTUSE_MENUFUNCS);
	}else
	{
		MenuChange( &AxisScreenItem );
	}
}

void InitJoystickList ( MENU * /*Menu*/ )
{
	int i, j;
	bool jsfound = false;

	// if no joysticks connected, display error message & return to last menu...
	for (i = 0; i < Num_Joysticks; i++)
	{
		if (JoystickInfo[i].connected)
		{
			jsfound = true;
			break;
		}
	}

	if (!jsfound)
	{	PrintErrorMessage (LT_NoJoysticks/*"No Joysticks Connected~~(you cannot connect a joystick while the game is running)"*/, 1, nullptr, ERROR_DONTUSE_MENUFUNCS);
		return;
	}

	JoystickList.items = 0;
	JoystickList.display_items = 3;
	JoystickList.top_item = 0;
	JoystickMap[JoystickList.selected_item] = 0;

	j = 0;
	for (i = 0; i < Num_Joysticks; i++)
	{
		if ( JoystickInfo[i].connected )
		{
			copy_string( (char*)JoystickList.item[j], sizeof(JoystickList.item[0]), JoystickInfo[i].Name );
			JoystickList.items++;
			JoystickMap[j] = i;
			j++;
		}
	}

}


void InitJoystickAxisConfig ( MENU * /*Menu*/)
{
	int i, j;
	SCRPOLY_RGB light, dark, polycol[NUM_SHIP_AXIS_ACTIONS][2];
	float sensitivity;

	light.R = 64;
	light.G = 255;
	light.B = 64;
	light.Trans = 0;
	dark.R = 0;
	dark.G = 0;
	dark.B = 0;
	dark.Trans = 0;

	polycol[0][0] = dark;
	polycol[0][1] = light;

	polycol[1][0] = light;
	polycol[1][1] = dark;


	JoystickAxisList.items = 0;
	JoystickAxisList.display_items = 1;
	JoystickAxisList.top_item = 0;
	JoystickAxisList.selected_item = 0;

	j = 0;
	for (i = 0; i < MAX_JOYSTICK_AXIS; i++)
	{
		if (JoystickInfo[JoystickMap[JoystickList.selected_item]].Axis[i].exists)
		{
			if(JoystickInfo[JoystickMap[JoystickList.selected_item]].Axis[i].name)
			{
				copy_string(
					(char*)JoystickAxisList.item[j],
					sizeof(JoystickAxisList.item[0]),
					JoystickInfo[JoystickMap[JoystickList.selected_item]].Axis[i].name
					);
			}
			else
			{
				snprintf(
					(char*)JoystickAxisList.item[j],
					sizeof(JoystickList.item[0]),
					"Axis %d",
					j
					);
			}
			JoystickAxisList.items++;
			AxisMap[j] = i;
			j++;
		}
	}

	for (i = 0; i < NUM_SHIP_AXIS_ACTIONS; i++)
	{
		if (JoystickInfo[JoystickMap[JoystickList.selected_item]].Axis[AxisMap[0]].action == ShipAxisLookup[i])
		{
			AxisActionList.selected_item = i;
			break;
		}
	}

	AxisSlider.min = 0;
	AxisSlider.max = JoystickAxisList.items - 1;
	AxisSlider.step = 1;
	AxisSlider.value = JoystickAxisList.selected_item;
	AxisSlider.FuncUser = AxisName;
	AxisSlider.FuncSet = SetAxisSlider;

	AxisActionSlider.min = 0;
	AxisActionSlider.max = AxisActionList.items - 1;
	AxisActionSlider.step = 1;
	AxisActionSlider.value = AxisActionList.selected_item;
	AxisActionSlider.FuncUser = AxisActionName;
	AxisActionSlider.FuncSet = SetAxisActionSlider;

	AxisInvert = JoystickInfo[JoystickMap[JoystickList.selected_item]].Axis[AxisMap[0]].inverted;
	FineControl = JoystickInfo[JoystickMap[JoystickList.selected_item]].Axis[AxisMap[0]].fine;
	DeadzoneSlider.value = JoystickInfo[JoystickMap[JoystickList.selected_item]].Axis[AxisMap[0]].deadzone;
	sensitivity = JoystickInfo[JoystickMap[JoystickList.selected_item]].Axis[AxisMap[0]].sensitivity;
	SensitivitySlider.value =
		( sensitivity < 1.0F ) ? (int) floorf( 0.49F + ( 100 * sensitivity - 1 ) / sensitivity ) : 100;

	// set up axis test scrpolys
	for (i = 0; i < NUM_AXIS_TEST_SCRPOLYS; i++)
	{
		AxisTestScrPoly[i] = FindFreeScrPoly();

		if (AxisTestScrPoly[i] == INDEX_NONE)
		{
			Msg("Title.c: InitJoystickAxisConfig() unable to allocate screen poly\n");
			exit(1);
		}

		ScrPolys[AxisTestScrPoly[i]].Type = SCRTYPE_Normal;
		ScrPolys[AxisTestScrPoly[i]].Flags = SCRFLAG_UseCoords;
		ScrPolys[AxisTestScrPoly[i]].Type = SCRTYPE_Normal;

		ScrPolys[AxisTestScrPoly[i]].Col1 = polycol[i][0];
		ScrPolys[AxisTestScrPoly[i]].Col2 = polycol[i][1];
		ScrPolys[AxisTestScrPoly[i]].Col3 = polycol[i][1];
		ScrPolys[AxisTestScrPoly[i]].Col4 = polycol[i][0];

		ScrPolys[AxisTestScrPoly[i]].Frm_Info = nullptr;
		AddScrPolyToTPage( AxisTestScrPoly[i], GetTPage( nullptr, 0 ) );
	}

	AxisPtr_mid = (AXISTEST_XPos + AXISTEST_Width / 2.0F) + VDUoffsetX;
	AxisPtr_mid *= ModeScaleX;

	AxisPtr_ymin = AXISTEST_YPos + VDUoffsetY;
	AxisPtr_ymax = AXISTEST_YPos + AXISTEST_Height + VDUoffsetY;

	AxisPtr_ymin *= ModeScaleY;
	AxisPtr_ymax *= ModeScaleY;

	UpdateAxisPtr( 0.0F );	// 0 = centered

}

// deltaX = -1 is fully left
// deltaX = +1 is fully right
void UpdateAxisPtr( float pos )
{
	float distance, dx, xmin[2], xmax[2];
	SCRPOLY_RGB light, dark, polycol[NUM_SHIP_AXIS_ACTIONS][2];
	int i;

	light.R = 64;
	light.G = 255;
	light.B = 64;
	light.Trans = 0;
	dark.R = 0;
	dark.G = 0;
	dark.B = 0;
	dark.Trans = 0;

	distance = (AXISTEST_Width / 2.0F) * ModeScaleX;

	if ( pos < -1.0F )
		pos = -1.0F;
	else if ( pos > 1.0F )
		pos = 1.0F;
	dx = pos * distance;

	if ( pos > 0.01F )
	{
		// right of centre
		polycol[0][0] = dark;
		polycol[0][1] = ( pos < 0.99F ) ? dark : light;
		polycol[1][0] = light;
		polycol[1][1] = dark;
	}
	else if ( pos < -0.01F )
	{
		// left of centre
		polycol[0][0] = dark;
		polycol[0][1] = light;
		polycol[1][0] = ( pos > -0.99F ) ? dark : light;
		polycol[1][1] = dark;
	}
	else
	{
		// in centre
		polycol[0][0] = dark;
		polycol[0][1] = light;
		polycol[1][0] = light;
		polycol[1][1] = dark;
	}

	xmin[0] = AxisPtr_mid - AXISTEST_PtrWidth;
	xmax[0] = AxisPtr_mid;
	xmin[1] = AxisPtr_mid;
	xmax[1] = AxisPtr_mid + AXISTEST_PtrWidth;

	for (i = 0; i < 2; i++)
	{
		ScrPolys[AxisTestScrPoly[i]].x1 = xmin[i] + dx;
		ScrPolys[AxisTestScrPoly[i]].y1 = AxisPtr_ymin;
		ScrPolys[AxisTestScrPoly[i]].x2 = xmin[i] + dx;
		ScrPolys[AxisTestScrPoly[i]].y2 = AxisPtr_ymax;
		ScrPolys[AxisTestScrPoly[i]].x3 = xmax[i] + dx;
		ScrPolys[AxisTestScrPoly[i]].y3 = AxisPtr_ymax;
		ScrPolys[AxisTestScrPoly[i]].x4 = xmax[i] + dx;
		ScrPolys[AxisTestScrPoly[i]].y4 = AxisPtr_ymin;
		ScrPolys[AxisTestScrPoly[i]].Col1 = polycol[i][0];
		ScrPolys[AxisTestScrPoly[i]].Col2 = polycol[i][1];
		ScrPolys[AxisTestScrPoly[i]].Col3 = polycol[i][1];
		ScrPolys[AxisTestScrPoly[i]].Col4 = polycol[i][0];
	}
}

void ChooseJoyAxis( MENUITEM * /*Item*/ )
{
	int i, joystick, axis, action;
	MENUITEM *ToggleItem=nullptr, *SliderItem=nullptr, *CheckItem=nullptr, *AxisActionItem=nullptr, *SensitivityItem=nullptr, *FineItem=nullptr;
	float sensitivity;

	joystick = JoystickMap[JoystickList.selected_item];
	axis = AxisMap[JoystickAxisList.selected_item];

	action = JoystickInfo[joystick].Axis[axis].action;

	AxisActionList.selected_item = 0;
	for (i = 0; i < NUM_SHIP_AXIS_ACTIONS; i++)
	{
		if (action == ShipAxisLookup[i])
		{
			AxisActionList.selected_item = i;
			break;
		}
	}
	AxisActionSlider.value = AxisActionList.selected_item;

	// find toggle & slider items...
	for( CheckItem = CurrentMenu->Item ; CheckItem->x >= 0 ; CheckItem++ )
	{
		if ( CheckItem->Variable == &AxisInvert)
			ToggleItem = CheckItem;

		if ( CheckItem->Variable == &DeadzoneSlider)
			SliderItem = CheckItem;

		if ( CheckItem->Variable == &AxisActionSlider )
			AxisActionItem = CheckItem;

		if ( CheckItem->Variable == &SensitivitySlider)
			SensitivityItem = CheckItem;

		if ( CheckItem->Variable == &FineControl )
			FineItem = CheckItem;
	}

	// set toggle...
	if (AxisInvert != JoystickInfo[JoystickMap[JoystickList.selected_item]].Axis[axis].inverted)
	{
		AxisInvert = !AxisInvert;
		DrawFlatToggleStatus( ToggleItem );
	}

	if ( FineControl != JoystickInfo[JoystickMap[JoystickList.selected_item]].Axis[axis].fine)
	{
		FineControl = !FineControl;
		DrawFlatToggleStatus( FineItem );
	}

	// set deadzone...
	DeadzoneSlider.oldvalue = DeadzoneSlider.value;
	DeadzoneSlider.value = JoystickInfo[JoystickMap[JoystickList.selected_item]].Axis[axis].deadzone;
	RedrawFlatMenuSlider( SliderItem );

	RedrawFlatMenuSlider( AxisActionItem );

	sensitivity = JoystickInfo[JoystickMap[JoystickList.selected_item]].Axis[ axis ].sensitivity;
	SensitivitySlider.oldvalue = SensitivitySlider.value;
	SensitivitySlider.value =
		( sensitivity < 1.0F ) ? (int) floorf( 0.49F + ( 100 * sensitivity - 1 ) / sensitivity ) : 100;
	RedrawFlatMenuSlider( SensitivityItem );

	LastMenu = CurrentMenu;
	VduClear();
	ProcessVduItems( &MENU_NEW_ConfigJoyAxis );
}

void InitShipActionList( void )
{
	int i;

	ShipActionList.items = 0;
	ShipActionList.display_items = 28;
	ShipActionList.top_item = 0;
	ShipActionList.selected_item = 0;
	for (i = 0; i < NUM_SHIP_ACTIONS; i++)
	{
		copy_string( (char*)ShipActionList.item[i], sizeof( ShipActionList.item[0] ), ShipActionText[i] );
		ShipActionList.items++;
	}

	AxisActionList.items = 0;
	AxisActionList.display_items = 7;
	AxisActionList.top_item = 0;
	AxisActionList.selected_item = 0;
	for (i = 0; i < NUM_SHIP_AXIS_ACTIONS; i++)
	{
		copy_string( (char*)AxisActionList.item[i], sizeof( AxisActionList.item[0] ), ShipAxisText[i] );
		AxisActionList.items++;
	}
}

void SetAxis( MENU * /*Menu*/ )
{
	int i;

	SetUpJoystickAxis(JoystickMap[JoystickList.selected_item]);

	// remove axistest scrpoly...
	for( i = 0; i < NUM_AXIS_TEST_SCRPOLYS; i++ )
		KillUsedScrPoly(AxisTestScrPoly[i]);
}

void SetAxisInv( MENUITEM * /*Item*/ )
{
	int axis;

	axis = AxisMap[JoystickAxisList.selected_item];
	JoystickInfo[JoystickMap[JoystickList.selected_item]].Axis[axis].inverted = !(JoystickInfo[JoystickMap[JoystickList.selected_item]].Axis[axis].inverted);
}

void SetAxisFineControl( MENUITEM * /*Item*/ )
{
	int axis;

	axis = AxisMap[JoystickAxisList.selected_item];
	JoystickInfo[JoystickMap[JoystickList.selected_item]].Axis[axis].fine = !(JoystickInfo[JoystickMap[JoystickList.selected_item]].Axis[axis].fine);
}

void SetAxisDeadzone( MENUITEM * /*Item*/ )
{
	int axis;

	axis = AxisMap[JoystickAxisList.selected_item];
	JoystickInfo[JoystickMap[JoystickList.selected_item]].Axis[axis].deadzone = DeadzoneSlider.value;

	SetUpJoystickAxis(JoystickMap[JoystickList.selected_item]);
}

void SetAxisSensitivity( MENUITEM * /*Item*/ )
{
	int axis;

	axis = AxisMap[JoystickAxisList.selected_item];
	JoystickInfo[JoystickMap[JoystickList.selected_item]].Axis[axis].sensitivity =
		( SensitivitySlider.value < 100 ) ?	1.0F / ( 100 - SensitivitySlider.value ) : 1.0F;
}

void CheckJoyAxis( int * /*dummy*/ )
{
	int joystick = JoystickMap[JoystickList.selected_item];
	int axis;
	float pos;


	const char * left;
	const char * right;

	axis = AxisMap[JoystickAxisList.selected_item];

	pos = (float) joy_axis_state[ joystick ][ axis ];

	pos = pos * JoystickInfo[ joystick ].Axis[ axis ].sensitivity;

	if ( JoystickInfo[ joystick ].Axis[ axis ].fine )
		pos *= (float) fabsf( pos );

	UpdateAxisPtr( pos );

	if (JoystickInfo[joystick].Axis[axis].inverted)
	{
		left = ShipAxisSeperateText[AxisActionList.selected_item * 2 + 1];
		right = ShipAxisSeperateText[AxisActionList.selected_item * 2];
	}
	else
	{
		right = ShipAxisSeperateText[AxisActionList.selected_item * 2 + 1];
		left = ShipAxisSeperateText[AxisActionList.selected_item * 2];
	}

	copy_string(AxisExtremeLeftText, sizeof( AxisExtremeLeftText ), left);
	copy_string(AxisExtremeRightText, sizeof( AxisExtremeRightText ), right);

	// if choosing axis, & selected item has changed...
	if (CurrentListItem)
	{
		if ((LIST *)CurrentListItem->Variable == &JoystickAxisList)
			ChooseJoyAxis( nullptr );
	}
}

void ExitJoySetup( MENU * /*Menu*/ )
{
	int joystick, i, j, k;

	for ( i = 0; i < JoystickList.items; i++ )
	{
		joystick = JoystickMap[ i ];

		// check all axis
		for (j = 0; j < MAX_JOYSTICK_AXIS; j++)
		{
			if ( JoystickInfo[ joystick ].Axis[ j ].exists &&  JoystickInfo[ joystick ].Axis[ j ].action )
			{
				JoystickInfo[ joystick ].assigned = true;
			}
		}

		// check all povs
		for (j = 0; j < JoystickInfo[ joystick ].NumPOVs; j++)
		{
			for ( k = 0; k < MAX_POV_DIRECTIONS; k++ )
			{
				if ( JoystickInfo[ joystick ].POV[ j ].action[ k ] )
				{
					JoystickInfo[ joystick ].assigned = true;
				}
			}
		}

		// check all buttons
		for (j = 0; j < JoystickInfo[ joystick ].NumButtons; j++)
		{
			if ( JoystickInfo[ joystick ].Button[ j ].action )
			{
				JoystickInfo[ joystick ].assigned = true;
			}
		}
	}

	write_config( player_config, biker_config );
}

void ExitMouseSetup( MENU * /*Menu*/ )
{
	{
		*player_config = Config;
		write_config( player_config, biker_config );
	}
}


void GoToNextLevel( MENUITEM * /*Item*/ )
{
#ifdef __3DS__
	/* [3DS] Force VDU flush before handing off to the game-status machine.
	 *
	 * MenuAbort() (called later inside STATUS_StartingSinglePlayer) only invokes
	 * VduClear() when CameraStatus == CAMERA_AtLeftVDU || CAMERA_AtRightVDU.
	 * When GoToNextLevel is triggered from the disc/bike-select menu the camera
	 * is NOT positioned at either VDU, so that guard never fires.
	 *
	 * The result: SCRTYPE_Normal screen-poly boxes (text backgrounds, slider
	 * backgrounds) and the TextStack[] entries are left live.  Those polys are
	 * re-submitted every frame and render on top of the 3D scene as a
	 * "hall of mirrors" text overlay throughout gameplay.
	 *
	 * Fix: call VduClear() here unconditionally so everything is flushed
	 * before the status machine takes over, regardless of camera position. */
	VduClear();

	/* [3DS] Flush the input buffer before entering gameplay.
	 *
	 * The 3DS input layer accumulates key events across ReadInput() calls.
	 * Title-screen navigation (D-pad, A, Start/B = SDLK_ESCAPE) can leave
	 * buffered SDLK_ESCAPE events.  When the game status machine reaches
	 * STATUS_SinglePlayer, MainGame() calls MenuProcess() on its very first
	 * frame.  Any queued SDLK_ESCAPE is immediately consumed there and opens
	 * the in-game escape menu (MENU_InGameSingle), whose first visible item
	 * is "Set Up Biker" -> MENU_SetUpBiker.  That menu then renders over the
	 * 3D scene every frame, producing the persistent text overlay.
	 *
	 * Fix: drop all buffered input here so MenuProcess() starts clean. */
	input_buffer_reset();
#endif
	StartASinglePlayerGame( nullptr );
}

void TitleLoadGame( MENUITEM * /*Item*/ )
{
	LoadASinglePlayerGame( nullptr );
}


void RestoreDefaultControlSettings( MENUITEM * /*Item*/ )
{
	// replace config...
	Config = default_config;
	Config.bike = ValidBikeSelected( Config.bike );
	SelectedBike = Config.bike;
	ReInitJoysticks();
	DefaultJoystickSettings( &Config );

	// re-init controls...
	InitControls( nullptr );

	LastMenu = CurrentMenu;
	VduClear();
	ProcessVduItems( CurrentMenu );
}

void PrepareNextLevelStart( MENU * /*Menu*/ )
{
	LoadLevelText( nullptr );
	MyGameStatus = STATUS_WaitingToStartSinglePlayer;
}

void HostAboutToStart( MENUITEM *Item )
{
	if( TeamGame )
	{
		MenuChange( &NewTeamItem );
	}else
	{
		MyGameStatus = STATUS_WaitingToStartMultiPlayerHost;
		MenuChange( Item );
	}
}

void ExitSoundMenu( MENU * /*Menu*/ )
{
	write_config( player_config, biker_config );
	SetGamePrefs();	// the volumes are in the main config
}

void SendQuickText( MENUITEM * /*Item*/ )
{
	MenuExit();
	SendGameMessage(MSG_TEXTMSG, 0, 0, TEXTMSGTYPE_QuickTaunt, 0);
	QuickText.text[0] = 0;
	JustExitedMenu = false;
	flush_input = true;
}
void SendQuickTextWhisper( MENUITEM * /*Item*/ )
{
	MenuExit();
	SendGameMessage(MSG_TEXTMSG, 0, 0, TEXTMSGTYPE_QuickTauntWhisper, 0);
	QuickTextWhisper.text[0] = 0;
	JustExitedMenu = false;
	flush_input = true;
}


void InitCrystalsFoundText( MENU * /*Menu*/ )
{
	if ( CrystalsFound == 1 )
	{
		snprintf( CrystalsFoundText, sizeof( CrystalsFoundText ), LT_OneCrystalFound, CrystalsFound );
	}
	else
	{
		snprintf( CrystalsFoundText, sizeof( CrystalsFoundText ), LT_CrystalsFound, CrystalsFound );
	}

	if ( PickupState.gold_bars() == 1 )
	{
		snprintf( GoldBarsFoundText, sizeof( GoldBarsFoundText ), LT_OneGoldBarFound, (int)PickupState.gold_bars() );
	}
	else
	{
		snprintf( GoldBarsFoundText, sizeof( GoldBarsFoundText ), LT_GoldBarsFound, (int)PickupState.gold_bars() );
	}

	if( Secrets == 1 )
	{
		snprintf( SecretsFoundText, sizeof( SecretsFoundText ), LT_OneSecretFoundOutOf, Secrets, TotalSecrets );
	}
	else
	{
		snprintf( SecretsFoundText, sizeof( SecretsFoundText ), LT_SecretsFoundOutOf, Secrets, TotalSecrets );
	}

	if( EnemyState.enemies_killed() == 1 )
	{
		snprintf( EnemiesKilledText, sizeof( EnemiesKilledText ), LT_OneEnemyKilled, (int)EnemyState.enemies_killed(), (int)EnemyState.enemies_in_level() );
	}
	else
	{
		snprintf( EnemiesKilledText, sizeof( EnemiesKilledText ), LT_EnemysKilled, (int)EnemyState.enemies_killed(), (int)EnemyState.enemies_in_level() );
	}

	if ( ( ( LevelTimeTaken / 60 ) == 1 ) && ( ( (int)LevelTimeTaken % 60 ) == 1 ) )
	{
		snprintf( TimeTakenText, sizeof( TimeTakenText ), LT_TimeTaken1/*"time taken %d min %d sec"*/,	(int)(LevelTimeTaken / 60),	(int)((int)LevelTimeTaken % 60) );
	}
	if ( ( ( LevelTimeTaken / 60 ) != 1 ) && ( ( (int)LevelTimeTaken % 60 ) == 1 ) )
	{
		snprintf( TimeTakenText, sizeof( TimeTakenText ), LT_TimeTaken2/*"time taken %d mins %d sec"*/,	(int)(LevelTimeTaken / 60),	(int)((int)LevelTimeTaken % 60) );
	}
	if ( ( ( LevelTimeTaken / 60 ) == 1 ) && ( ( (int)LevelTimeTaken % 60 ) != 1 ) )
	{
		snprintf( TimeTakenText, sizeof( TimeTakenText ), LT_TimeTaken3/*"time taken %d min %d secs"*/,	(int)(LevelTimeTaken / 60),	(int)((int)LevelTimeTaken % 60) );
	}
	if ( ( ( LevelTimeTaken / 60 ) != 1 ) && ( ( (int)LevelTimeTaken % 60 ) != 1 ) )
	{
		snprintf( TimeTakenText, sizeof( TimeTakenText ), LT_TimeTaken4/*"time taken %d mins %d secs"*/,	(int)(LevelTimeTaken / 60),	(int)((int)LevelTimeTaken % 60) );
	}
}

void SelectGoldBarModel( MENU * /*Menu*/ )
{
	ShowHoloModel( TITLE_MODEL_GoldBar );
}

void AfterSpecialMessage( MENUITEM * /*Item*/ )
{
	switch( GameCompleted )
	{
	case GameComplete::GotAllCrystalsSoFar:
		MenuChangeEx( &MENU_NEW_BetweenLevels );
		return;
	default:
		break;
	}

	ReleaseView();
	MyGameStatus = STATUS_Title;
	MenuRestart( &MENU_Start );
	TitleInitDone = false;
	InitialTexturesSet = false;
	InitScene();
	InitView();
}

void NextLevelOrGameComplete( MENUITEM * /*Item*/ )
{
	// kill off hololight, holopad & holo-object
	KillHoloModel();
	Models[BackgroundModel[TITLE_MODEL_HoloLight]].Visible = 0;
	Models[BackgroundModel[TITLE_MODEL_Holopad]].Visible = 0;

	switch( GameCompleted )
	{
	case GameComplete::NotComplete:
		MenuChangeEx( &MENU_NEW_BetweenLevels );
		return;
	case GameComplete::WithoutAllCrystals:
		MenuChangeEx( &MENU_NEW_GeneralLoading );
		MyGameStatus = STATUS_WaitingToStartEndGameSequence;
		return;
	case GameComplete::Cheated:
		copy_string( GameCompleteText, sizeof( GameCompleteText ), GameCompleteWithCheating );
		break;
	case GameComplete::GotAllCrystalsSoFar:
		copy_string( GameCompleteText, sizeof( GameCompleteText ), GameCompleteGotAllCrystalsSoFar );
		break;
	case GameComplete::WithAllCrystals:
		MenuChangeEx( &MENU_NEW_GeneralLoading );
		MyGameStatus = STATUS_WaitingToStartEndGameSequence;
		return;
	case GameComplete::WithAllCrystalsExceptLast:
		MenuChangeEx( &MENU_NEW_GeneralLoading );
		MyGameStatus = STATUS_WaitingToStartEndGameSequence;
		return;
	}

	MenuChangeEx( &MENU_NEW_SpecialMessage );
}

char TypeFileName( TEXT * /*t*/, char c )
{
	switch ( c )
	{
	case '\\':
	case '/':
	case ':':
	case '*':
	case '?':
	case '"':
	case '<':
	case '>':
	case '|':
		return 0;
	default:
		return c;
	}
}


const char *CTF_Type( SLIDER *s )
{
	switch ( s->value )
	{
	case CTF_STANDARD:
		return LT_CTF_Normal/*"normal"*/;
	case CTF_MUST_CARRY:
		return LT_CTF_MustCarry/*"carry it back"*/;
	case CTF_CAN_CARRY:
		return LT_CTF_CanCarry/*"can pick up"*/;
	case CTF_ONE_TOUCH:
		return LT_CTF_OneTouch/*"1 touch return"*/;
	case CTF_NO_RETURN:
		return LT_CTF_NoReturn/*"can't pick up"*/;
	default:
		return LT_CTF_Standard/*"standard"*/;
	}
}


bool ListDelete( LIST *l, int item )
{
	if ( item >= 0 && item < l->items )
	{
		while ( ++item < l->items )
		{
			copy_string( (char*)l->item[ item - 1 ], sizeof( l->item[ 0 ] ), (char*)l->item[ item ] );
		}
		l->items--;
		if ( l->selected_item >= l->items )
			l->selected_item = l->items - 1;
		if ( l->top_item >= l->items )
			l->top_item = l->items - 1;
		return true;
	}
	else
		return false;
}


void InGameSaveASinglePlayerGame( MENUITEM *item )
{
	if ( InGameSave( item ) )
	{
		copy_string( (char*)LoadSavedGameList.item[ LoadSavedGameList.selected_item ], sizeof( LoadSavedGameList.item[ 0 ] ), SavedGameInfo( LoadSavedGameList.selected_item ) );
	}
}


void SaveMacros( MENUITEM * /*Item*/ )
{
	copy_string( player_config->macro1, sizeof( player_config->macro1 ), MacroText1.text );
	copy_string( player_config->macro2, sizeof( player_config->macro2 ), MacroText2.text );
	copy_string( player_config->macro3, sizeof( player_config->macro3 ), MacroText3.text );

	write_config( player_config, biker_config );
}

bool SetGamma( SLIDER *slider )
{
	double tempgamma;

	tempgamma = Gamma;

	Gamma = (double)((float)slider->value / 100.0F);

	// convert to float to get rid of small rounding errors
	if ( (float)tempgamma == (float)Gamma )
		return true;

	DebugPrintf("Gamma set to %f\n",Gamma);

	ReleaseView();
	if ( !InitView() )
	{
		Msg("Failed to InitView() in SetGamma()\n");
		exit( 1 );
	}

	InitialTexturesSet = false;

	if( MyGameStatus == STATUS_Title )
	{
		FadeHoloLight(HoloLightBrightness);
		DarkenRoom2(RoomDarkness);
	}

	return true;
}

bool SetWaterDetail( SLIDER *slider )
{
	switch( slider->value )
	{
	case 1:
		VideoOpts.WATER_CELLSIZE = 128.0F;
		break;
	case 2:
		VideoOpts.WATER_CELLSIZE = 64.0F;
		break;
	default:
		VideoOpts.WATER_CELLSIZE = 64.0F;
	}

	return true;
}

bool SetTextScale( SLIDER *slider )
{
	FontWidth = 8.0F + (4.0F*slider->value);
	FontHeight = 8.0F + (4.0F*slider->value);
	return true;
}

bool SetNumPrimaryPickups( SLIDER *slider )
{
	NumPrimaryPickups = slider->value;

	return true;
}

const char *AxisName( SLIDER *s )
{
	return ( s->value >= 0 && s->value < JoystickAxisList.items ) ? (char*)JoystickAxisList.item[ s->value ] : nullptr;
}


const char *AxisActionName( SLIDER *s )
{
	return ( s->value >= 0 && s->value < AxisActionList.items ) ? (char*)AxisActionList.item[ s->value ] : nullptr;
}


bool SetAxisSlider( SLIDER *s )
{
	if ( s->value >= 0 && s->value < JoystickAxisList.items )
	{
		if ( JoystickAxisList.selected_item != s->value )
		{
			JoystickAxisList.selected_item = s->value;
			ChooseJoyAxis( nullptr );
		}
		return true;
	}
	else
		return false;
}


bool SetAxisActionSlider( SLIDER *s )
{
	if ( s->value >= 0 && s->value < AxisActionList.items )
	{
		int joystick = JoystickMap[JoystickList.selected_item];
		int axis;

		AxisActionList.selected_item = s->value;
		axis = AxisMap[JoystickAxisList.selected_item];
		JoystickInfo[joystick].Axis[axis].action = ShipAxisLookup[ AxisActionList.selected_item ];
		CheckJoyAxis( nullptr );
		return true;
	}
	else
		return false;
}

/* The holo-model's grow / shrink animation state. */
enum class HoloModel : int
{
	Done,
	Expand,
	Shrink,
};

float HoloModelTimer;
HoloModel HoloModelMode;
u_int16_t NextHoloModel;

constexpr auto HOLOSCANSPEED = 0.5F;
constexpr int NUM_HOLO_SCANPLANES = 2;
PLANE HoloPlane[ NUM_HOLO_SCANPLANES ] = {
	{ 0.0F, 0.0F, -1.0F, 0.0F },
	{ 0.0F, 0.0F, 1.0F, 0.0F },
};
float MinHoloPlaneOffset[ NUM_HOLO_SCANPLANES ];
float MaxHoloPlaneOffset[ NUM_HOLO_SCANPLANES ];
u_int8_t CurrentHoloPlane;
float CurrentHoloOffset;

void InitHoloScanLine( void )
{
	int i;

	CurrentHoloPlane = 0;

	for( i = 0; i < NUM_HOLO_SCANPLANES; i++ )
	{
		HoloPlane[ i ].Offset = 0.0F;
		GetExtremeOffsets( CurrentHoloModel, &HoloPlane[ i ], &MinHoloPlaneOffset[ i ], &MaxHoloPlaneOffset[ i ] );
	}

	CurrentHoloOffset = MinHoloPlaneOffset[ CurrentHoloPlane ];
}

VECTOR HoloRot = { 0.0F, 0.0F, 0.0F };

void PlotHoloScanLine( void )
{
	MATRIX Mat_R;
	PLANE tempplane;

	if ( CurrentHoloOffset >= MaxHoloPlaneOffset[ CurrentHoloPlane ] )
	{
		if (++CurrentHoloPlane == NUM_HOLO_SCANPLANES)
		{
			CurrentHoloPlane = 0;
		}

		CurrentHoloOffset = MinHoloPlaneOffset[ CurrentHoloPlane ];
	}

	KillLines();


	BuildRotMatrix(0.0F, HoloRot.y, 0.0F, &Mat_R);
	tempplane = HoloPlane[ CurrentHoloPlane ];
	tempplane.Offset = CurrentHoloOffset;
	ApplyMatrix( &Mat_R, &HoloPlane[ CurrentHoloPlane ].Normal, &tempplane.Normal);

	if (!SetUpLines( CurrentHoloModel, tempplane, &HoloRot))
		Msg("SetUpLines() returned false");

	Models[ CurrentHoloModel ].IntersectionPlane = HoloPlane[ CurrentHoloPlane ];

	CurrentHoloOffset += HOLOSCANSPEED * framelag;
}


void KillHoloModel( void )
{

	if ( CurrentHoloModel != INDEX_NONE )
		KillUsedModel( CurrentHoloModel );

	CurrentHoloModel = INDEX_NONE;

}

bool FlyGirlActive = false;

void LoadHoloModel( u_int16_t model )
{
	int i;

	if ( CurrentHoloModel != INDEX_NONE )
	{
		KillHoloModel();
	}

	if ( model == TITLE_MODEL_ExtraModels )
	{
		FlyGirlActive = true;
		HoloModelScale = 1.0F;
		for( i = 0; i < MAXBIKETYPES; i++ )
		{
			if ( HoloModelLookup[ i ] == model )
			{
				HoloModelScale = HoloScaleLookupTable[ i ];
				break;
			}
		}
		return;
	}
	else
	{
		FlyGirlActive = false;
	}

	CurrentHoloModel = FindFreeModel();

	if (CurrentHoloModel != INDEX_NONE)
	{
		HoloModelScale = 1.0F;
		for( i = 0; i < MAXBIKETYPES; i++ )
		{
			if ( HoloModelLookup[ i ] == model )
			{
				HoloModelScale = HoloScaleLookupTable[ i ];
				break;
			}
		}

		Models[CurrentHoloModel].Pos = BikePos;
		Models[CurrentHoloModel].Mat = MATRIX_Identity;
		MatrixTranspose ( &Models[ CurrentHoloModel ].Mat, &Models[ CurrentHoloModel ].InvMat );
		Models[CurrentHoloModel].Group = 0;
		Models[CurrentHoloModel].Func = MODFUNC_ScaleXYZandRotate;
		Models[CurrentHoloModel].ModelNum = model;
		Models[CurrentHoloModel].Xscale = 0.0F;
		Models[CurrentHoloModel].Yscale = HoloModelScale;
		Models[CurrentHoloModel].Zscale = 0.0F;
		Models[CurrentHoloModel].Scale = 1.0F;
		Models[CurrentHoloModel].Visible = 1;
		Models[CurrentHoloModel].Frame = 0;
		Models[CurrentHoloModel].InterpFrame = 0;
		Models[CurrentHoloModel].InterpTime = 0;
		Models[CurrentHoloModel].Rot.x = 0.0F;
		Models[CurrentHoloModel].Rot.y = 0.0F;
		Models[CurrentHoloModel].Rot.z = 0.0F;
		Models[CurrentHoloModel].Flags = MODFLAG_Original;
	}
}

void ScaleHoloModel( float scale )
{
	if( CurrentHoloModel != INDEX_NONE )
	{
		Models[CurrentHoloModel].Xscale = scale * HoloModelScale;
		Models[CurrentHoloModel].Yscale = HoloModelScale;
		Models[CurrentHoloModel].Zscale = scale * HoloModelScale;
	}
}

constexpr auto HOLO_SPEECH_DELAY = 60.0F;
float HoloSpeechDelay;
bool HoloSpeechDone = false;

// specify INDEX_NONE for no new model
void ShowHoloModel( u_int16_t model )
{
	HoloSpeechDelay = HOLO_SPEECH_DELAY;
	HoloSpeechDone = false;

	if ( ( CurrentHoloModel == INDEX_NONE ) && !FlyGirlActive )
	{
		if ( model == INDEX_NONE  )
			return;

		LoadHoloModel( model );
		HoloModelTimer = 0.0F;
		HoloModelMode = HoloModel::Expand;

	}else
	{
		KillLines();

		switch( HoloModelMode )
		{
		case HoloModel::Done:
			HoloModelMode = HoloModel::Shrink;
			break;
		case HoloModel::Expand:
			HoloModelMode = HoloModel::Shrink;
			break;
		case HoloModel::Shrink:
			break;
		}
	}

	NextHoloModel = model;
}

VECTOR flygirloffset = { 0.0F, 20.0F, 0.0F };

void ProcessFlyGirl( float scale )
{
	MATRIX TempMatrix, TempRotMatrix, TempTransMatrix;
	VECTOR flygirlpos;

	flygirlpos = BikePos;
	flygirlpos.y += flygirloffset.y;

	TempMatrix = MATRIX_Identity;
	TempMatrix._11 *= scale * HoloModelScale;
	TempMatrix._22 *= HoloModelScale;
	TempMatrix._33 *= scale * HoloModelScale;

	BuildRotMatrix(0.0F, HoloRot.y, 0.0F, &TempRotMatrix);

	MatrixMultiply( &TempMatrix, &TempRotMatrix, &TempTransMatrix );

	UpdateFlyGirl( &flygirlpos, &TempTransMatrix, true );

}

void ProcessHoloModel( void )
{
	bool reload = false;

	HoloRot.y -= 0.5F * framelag;
	if (HoloRot.y < 0.0F)
		HoloRot.y += 360.0F;

	HoloRot.x = 0.0F;
	HoloRot.z = 0.0F;

	if ( ( CurrentHoloModel == INDEX_NONE ) && !FlyGirlActive )
	{
		return;
	}


	switch( HoloModelMode )
	{
	case HoloModel::Done:
		if( !FlyGirlActive )
		{
			PlotHoloScanLine();
		}
		if ( !HoloSpeechDone )
		{
			if ( HoloSpeechDelay < 0.0F )
			{
				TriggerBikeSpeech( nullptr );
				HoloSpeechDone = true;
			}

			HoloSpeechDelay -= framelag;
		}
		if( FlyGirlActive )
		{
			ProcessFlyGirl((float)fabsf(HoloModelTimer));
		}
		return;
	case HoloModel::Expand:
		HoloModelTimer += framelag / 18.0F;
		break;
	case HoloModel::Shrink:
		HoloModelTimer -= framelag / 18.0F;
		if ( HoloModelTimer < 0.0F )
		{
			HoloModelMode = HoloModel::Expand;
			HoloModelTimer = (float)fabsf(HoloModelTimer);
			reload = true;
		}
		break;
	}

	if ( HoloModelTimer > 1.0F )
	{
		HoloModelMode = HoloModel::Done;
		HoloModelTimer = 1.0F;
	}

	if ( reload )
	{
		if ( NextHoloModel == INDEX_NONE )
		{
			if ( FlyGirlActive )
			{
				UpdateFlyGirl( &BikePos, &MATRIX_Identity, false );
				FlyGirlActive = false;
			}else
			{
				KillHoloModel();
			}
			HoloModelMode = HoloModel::Done;
			return;
		}
		else
		{
			LoadHoloModel( NextHoloModel );
		}
	}

	if( FlyGirlActive )
	{
		ProcessFlyGirl((float)fabsf(HoloModelTimer));
	}else
	{
		UpdateFlyGirl( &BikePos, &MATRIX_Identity, false );
		ScaleHoloModel( (float)fabsf(HoloModelTimer));
	}

	if( ( HoloModelMode == HoloModel::Done ) && ( !FlyGirlActive ) )
	{
		InitHoloScanLine();
	}
}


bool DeletePilot( LIST *l, int item )
{
	static char fname[ 255 ];

	snprintf( fname, sizeof( fname ), "pilots\\%s.txt", l->item[ item ] );
	if ( l->items > 1 && delete_file( fname ) && ListDelete( l, item ) )
	{
		SelectPilot( nullptr );
		return true;
	}
	else
		return false;
}

void ToggleBikeEngines( MENUITEM * /*Item*/ )
{
}

void InitTitleMessaging( void )
{
	int i;

	for( i = 0; i < TITLE_TEXT_MSGS_STORED; i++ )
	{
		TitleMessage[ i ][ 0 ] = 0;
	}

	TitlePlayerMessage.text[ 0 ] = 0;
}


void WatchPlayerSelected( MENUITEM * /*Item*/)
{
	WatchPlayerSelect.value = HostGamePlayersWhoIAm[HostPlayersList.selected_item];
}

void InitWatchList( MENU * /*Menu*/ )
{
	BYTE i;

	// refresh the list of players so we can select one for watch mode
	HostPlayersList.items = 0;
	for(i = 0; i < MAX_PLAYERS; i++ )
	{
		if ( GameStatus[ i ] == STATUS_Normal || i == WhoIAm )
		{
			copy_string( (char*)HostPlayersList.item[ HostPlayersList.items ], sizeof( HostPlayersList.item[ HostPlayersList.items ] ), Names[ i ] );

			if(i == WhoIAm)
				append_string( (char*)HostPlayersList.item[ HostPlayersList.items ], sizeof( HostPlayersList.item[ HostPlayersList.items ] ), " (YOU)");

			HostGamePlayersWhoIAm[ HostPlayersList.items ] = i;
			HostPlayersList.items++;
		}
	}

	copy_string( (char*)HostPlayersList.item[ HostPlayersList.items ], sizeof( HostPlayersList.item[ 0 ] ), "--OBSERVATORY--" );
	HostGamePlayersWhoIAm[ HostPlayersList.items ] = MAX_PLAYERS+1;
	HostPlayersList.items++;

	HostPlayersList.display_items = MAX_PLAYERS;
	HostPlayersList.selected_item = -1;
}

void RefreshHostPlayersList( LIST * /*List*/ )
{
	BYTE i;

	HostPlayersList.items = 0;

	for(i = 0; i < MAX_PLAYERS; i++ )
	{
		if ( GameStatus[ i ] == STATUS_Normal && i != WhoIAm)
		{
			copy_string( (char*)HostPlayersList.item[ HostPlayersList.items ], sizeof( HostPlayersList.item[ HostPlayersList.items ] ), Names[ i ] );
			HostGamePlayersWhoIAm[ HostPlayersList.items ] = i;
			HostPlayersList.items++;
		}
	}
}

void InitHostMenu( MENU * /*Menu*/ )
{
	HostPlayersList.display_items = 16;
	HostPlayersList.selected_item = -1;
	HostPlayersList.FuncInfo = RefreshHostPlayersList;
}

void HostListPlayerSelected( MENUITEM * /*Item*/ )
{
	// this is called directly after a player is selected
	SendGameMessage(MSG_YOUQUIT, 0, (BYTE) HostGamePlayersWhoIAm[HostPlayersList.selected_item] , 0, 0);

}

void InitHostWaitingToStart( MENU *Menu )
{
	GetInitialPlayers( Menu );
}

void TitleReset( MENUITEM * /*item*/ )
{
	MenuAbort();
	SetInitialTitleParams();
	PlaceObjects();
	TitleInitDone = false;
	CameraStatus = CAMERA_AtStart;
	QuickStart = QuickStartMode::None;
}

void SetTitleNotify( const char * str )
{
	copy_string( NotifyMessage, sizeof( NotifyMessage ), str );
	QuickStart = QuickStartMode::Notify;
}

void InitInGameLevelSelect( MENU *menu )
{
	MENUITEM *item;

	for ( item = menu->Item; item->x >= 0; item++ )
	{
		if ( item->FuncDraw == DrawToggle )
			item->Variable = &IsHost;
	}
}

void InitBattleMenu( MENU *menu )
{
	MENUITEM *item;

	for ( item = menu->Item; item->x >= 0; item++ )
	{
		switch ( item->y  )
		{
		case TITLE_MODEL_Disc4:
			item->StrPnt = (u_int8_t*)LT_MENU_NEW_Battle3;
			item->FrameNo = 2;
			item->Value = nullptr;
			item->FuncSelect = MenuItemBack;
			break;
		case TITLE_MODEL_Disc5:
			item->StrPnt = (u_int8_t*)"Blank";
			item->FrameNo = 2;
			item->Value = nullptr;
			item->FuncSelect = nullptr;
			break;
		}
	}
}

//
//
//
//  MENU PROCESSING
//
//
//

bool ProcessSelectKeydef( int Key )
{
	bool done;

	done = false;
	if (StackStatus == DISC_NOTHING)
	{
		switch(Key)
		{

		case UP_MOUSE:
		case SDLK_UP:
			CursorUp();
			break;

		case DOWN_MOUSE:
		case SDLK_DOWN:
			CursorDown();
			break;

		case SDLK_LEFT:
			if ( CurrentMenuItem->FuncSelect == SelectKeyDef
				|| CurrentMenuItem->FuncSelect == SelectFlatMenuKey )
			{
				DEFKEY *kdef;

				kdef = (DEFKEY *)(CurrentMenuItem->Variable);
				if ( kdef->selected_key > 0 )
				{
					kdef->selected_key--;
					PlayCursorSfx();
					if ( CurrentMenuItem->FuncSelect == SelectFlatMenuKey )
						CheckKeysForChanges();
				}
			}else
			CursorLeft();
			break;

		case SDLK_RIGHT:
			if ( CurrentMenuItem->FuncSelect == SelectKeyDef
				|| CurrentMenuItem->FuncSelect == SelectFlatMenuKey )
			{
				DEFKEY *kdef;

				kdef = (DEFKEY *)(CurrentMenuItem->Variable);
				if ( kdef->selected_key < kdef->def->keys - 1 )
				{
					kdef->selected_key++;
					PlayCursorSfx();
					if ( CurrentMenuItem->FuncSelect == SelectFlatMenuKey )
						CheckKeysForChanges();
				}
			}else
			CursorRight();
			break;

		case SDLK_HOME:
			CursorHome();
			break;

		case SDLK_END:
			CursorEnd();
			break;

		case SDLK_RETURN:
			if ( CurrentMenuItem->FuncSelect )
			{
				if ( CurrentMenuItem->FuncSelect == SelectKeyDef
					|| CurrentMenuItem->FuncSelect == SelectFlatMenuKey )
				{
					DEFKEY *kdef;

					kdef = (DEFKEY *)(CurrentMenuItem->Variable);
					if ( kdef->def->keys < MAX_KEYS_PER_CONTROL )
					{
						kdef->selected_key = kdef->def->keys++;
						kdef->def->key[ kdef->selected_key ] = (VirtualKeycode) 0;
						CurrentMenuItem->FuncSelect( CurrentMenuItem );
						if ( CurrentMenuItem->FuncSelect == SelectFlatMenuKey )
							CheckKeysForChanges();
					}
					else
						PlaySfx( SFX_Error, 1.0F );
				}
				else
					CurrentMenuItem->FuncSelect( CurrentMenuItem );
			}
			break;

		case SDLK_INSERT:
			if ( CurrentMenuItem->FuncSelect == SelectKeyDef
				|| CurrentMenuItem->FuncSelect == SelectFlatMenuKey )
			{
				DEFKEY *kdef;

				kdef = (DEFKEY *)(CurrentMenuItem->Variable);
				if ( kdef->def->keys < MAX_KEYS_PER_CONTROL )
				{
					kdef->selected_key = kdef->def->keys++;
					kdef->def->key[ kdef->selected_key ] = (VirtualKeycode) 0;
					CurrentMenuItem->FuncSelect( CurrentMenuItem );
					if ( CurrentMenuItem->FuncSelect == SelectFlatMenuKey )
						CheckKeysForChanges();
				}
				else
					PlaySfx( SFX_Error, 1.0F );
			}
			break;

		case SDLK_DELETE:
			if ( CurrentMenuItem->FuncSelect == SelectKeyDef
				|| CurrentMenuItem->FuncSelect == SelectFlatMenuKey )
			{
				DEFKEY *kdef;

				kdef = (DEFKEY *)(CurrentMenuItem->Variable);
				KeyDelete( kdef, kdef->selected_key );
			}

			if ( CurrentMenuItem->FuncSelect == SelectFlatMenuKey )
				CheckKeysForChanges();

			break;

		case SDLK_ESCAPE:
			MenuBack();
			done = true;
			break;

		case SDLK_PAGEUP:
			if ( CurrentMenu == &MENU_Keyboard )
			{
				if ( CurrentPage > 0 )
				{
					PlaySfx( SFX_InGameMenuSelect, 1.0F );
					SetKeyDefPage( CurrentPage - 1 );
				}
			}
			break;

		case SDLK_PAGEDOWN:
			if ( CurrentMenu == &MENU_Keyboard )
			{
				if ( CurrentPage < MaxPage - 1 )
				{
					PlaySfx( SFX_InGameMenuSelect, 1.0F );
					SetKeyDefPage( CurrentPage + 1 );
				}
			}
			break;

			// TODO - need to pass unicode char to this function
		}
	}

	return !done;
}


bool ProcessSlider( int Key )
{
	bool done;
	SLIDER *slider;
	MenuItemFunc set_fn;

	slider = (SLIDER *)SliderItem->Variable;

	done = false;
	switch( Key )
	{
	case SDLK_LEFT:
		PlayCursorSfx();
		slider->oldvalue = slider->value;
		DecrementSlider( SliderItem );
		break;
	case SDLK_RIGHT:
		PlayCursorSfx();
		slider->oldvalue = slider->value;
		IncrementSlider( SliderItem );
		break;
	case SDLK_HOME:
		PlayCursorSfx();
		slider->oldvalue = slider->value;
		SliderHome( SliderItem );
		break;
	case SDLK_END:
		PlayCursorSfx();
		slider->oldvalue = slider->value;
		SliderEnd( SliderItem );
		break;
	case SDLK_RETURN:
		done = true;
		break;
	case SDLK_ESCAPE:
		slider->oldvalue = slider->value;
		SliderCancel( SliderItem );
		done = true;
		break;
	default:
		break;
	}

	if (done)
	{
		if ( slider->FuncRefresh )
		{
			slider->FuncRefresh( slider );
		}
		if ( SliderItem->Value )
		{
			set_fn = (MenuItemFunc)(SliderItem->Value);
			set_fn ( SliderItem );
		}
	}

	return !done;
}


bool ProcessSlider2( int Key )
{
	bool done, redraw, refresh;
	SLIDER *slider;
	MenuItemFunc set_fn;

	slider = (SLIDER *)SliderItem->Variable;

	done = false;
	redraw = false;
	refresh = false;
	switch( Key )
	{
	case SDLK_LEFT:
		PlayCursorSfx();
		slider->oldvalue = slider->value;
		DecrementSlider( SliderItem );
		SliderSet( SliderItem );
		redraw = true;
		break;
	case SDLK_RIGHT:
		PlayCursorSfx();
		slider->oldvalue = slider->value;
		IncrementSlider( SliderItem );
		SliderSet( SliderItem );
		redraw = true;
		break;
	case SDLK_HOME:
		CursorHome();
		done = true;
		break;
	case SDLK_END:
		CursorEnd();
		done = true;
		break;
	case UP_MOUSE:
	case SDLK_UP:
		CursorUp();
		done = true;
		break;
	case DOWN_MOUSE:
	case SDLK_DOWN:
		CursorDown();
		done = true;
		break;
	case SDLK_ESCAPE:
		MenuBack();
		done = true;
		break;
	case SDLK_RETURN:
		refresh = true;
		done = true;
		break;
	default:
		if ( Key )
		{
			char *c;
			c = (char *) key_name( Key );
			if ( c && strlen( c ) == 1 )
			{
				CursorSearch( SearchKey( *c ) );
				if (CurrentMenuItem != SliderItem)
				{
					done = true;
				}
			}
		}
		break;
	}

	if ( ( refresh ) || ( CurrentMenuItem != SliderItem ) )
	{
		if ( slider->FuncRefresh )
		{
			slider->FuncRefresh( slider );
		}
	}


	if (redraw && ((CameraStatus == CAMERA_AtLeftVDU) || (CameraStatus == CAMERA_AtRightVDU)))
	{
		slider->redraw_req = true;
	}

	if (done || redraw)
	{
		if ( SliderItem->Value )
		{
			set_fn = (MenuItemFunc)(SliderItem->Value);
			set_fn ( SliderItem );
		}
	}

	return !done;
}


/* process list movement
   lists are not the rotating disks
   but text lists ...
   while in the pregame menu's */

bool ProcessList( int Key )
{
	bool done;
	MenuItemFunc FuncSet;
	int i;

	if (CurrentList->Static)
	{
		if ( Key == SDLK_ESCAPE || Key == RIGHT_MOUSE )
			CurrentList->Static = false;
		return true;
	}

	done = false;

	if ( CurrentList->selected_item < 0 )
		SelectListHome( CurrentList );

	if ( CurrentList->selected_item > CurrentList->items )
		SelectListEnd( CurrentList );

	switch( Key )
	{

	case SDLK_RIGHT:
		// if there is an item of the same height to the left, move to this item
		for (i = 0; i < CurrentList->items; i++)
		{
			if (i != CurrentList->selected_item && CurrentListItem->TextInfo[i] && CurrentListItem->TextInfo[CurrentList->selected_item])
			{
				if ((CurrentListItem->TextInfo[i]->ymin == CurrentListItem->TextInfo[CurrentList->selected_item]->ymin) &&
					(CurrentListItem->TextInfo[CurrentList->selected_item]->xmin < CurrentListItem->TextInfo[i]->xmin))
				{
					CurrentList->selected_item = i;
					PlayCursorSfx();
				}
			}
		}
		break;

	case SDLK_LEFT:
		// if there is an item of the same height to the right, move to this item
		for (i = 0; i < CurrentList->items; i++)
		{
			if (i != CurrentList->selected_item && CurrentListItem->TextInfo[i] && CurrentListItem->TextInfo[CurrentList->selected_item])
			{
				if ((CurrentListItem->TextInfo[i]->ymin == CurrentListItem->TextInfo[CurrentList->selected_item]->ymin) &&
					(CurrentListItem->TextInfo[CurrentList->selected_item]->xmin > CurrentListItem->TextInfo[i]->xmin))
				{
					CurrentList->selected_item = i;
					PlayCursorSfx();
				}
			}
		}
		break;

	case UP_MOUSE:
	case SDLK_UP:
		PlayCursorSfx();
		SelectListPrev( CurrentList );
		break;

	case DOWN_MOUSE:
	case SDLK_DOWN:
		PlayCursorSfx();
		SelectListNext( CurrentList );
		break;

	case SDLK_PAGEDOWN:
		PlayCursorSfx();
		SelectListNextPage( CurrentList );
		break;

	case SDLK_PAGEUP:
		PlayCursorSfx();
		SelectListPrevPage( CurrentList );
		break;

	case SDLK_HOME:
		PlayCursorSfx();
		SelectListHome( CurrentList );
		break;

	case SDLK_END:
		PlayCursorSfx();
		SelectListEnd( CurrentList );
		break;

	case LEFT_MOUSE:
	case SDLK_RETURN:
		FuncSet = (MenuItemFunc) CurrentMenuItem->Value;
		if ( FuncSet )
		{
			FuncSet( CurrentMenuItem );
		}
		done = true;
		break;

	case MIDDLE_MOUSE:
	case RIGHT_MOUSE:
	case SDLK_ESCAPE:
		CancelListSelection( CurrentList );
		done = true;
		if (CurrentMenuItem->highlightflags & TEXTFLAG_AutoSelect)
			MenuBack();
		break;

	case SDLK_DELETE:
		if ( CurrentList->FuncDelete )
		{
			if ( CurrentList->selected_item >= 0 && CurrentList->selected_item < CurrentList->items
				&& !CurrentList->FuncDelete( CurrentList, CurrentList->selected_item ) )
			{
				PlaySfx( SFX_Error, 1.0F );
			}
		}
		break;

	default:
		if ( Key )
		{
			char *c;
			c = (char *) key_name( Key );
			if ( c && strlen( c ) == 1 )
			{
				SelectListSearch( CurrentList, SearchKey( *c ) );
				PlayCursorSfx();
			}
		}
		break;
	}

	return !done;
}


bool ProcessText( int Key )
{
	bool done;
	TEXT *t;

	done = false;
	t = (TEXT *)(TextItem->Variable);

	switch( Key )
	{
	case SDLK_LEFT:
		TextLeft( (TEXT *)(TextItem->Variable) );
		break;
	case SDLK_RIGHT:
		TextRight( (TEXT *)(TextItem->Variable) );
		break;
	case SDLK_BACKSPACE:
		TextBackspace( (TEXT *)(TextItem->Variable) );
		break;
	case SDLK_DELETE:
		TextDelete( (TEXT *)(TextItem->Variable) );
		break;
	case SDLK_TAB:
		TextClear( (TEXT *)(TextItem->Variable) );
		break;
	case SDLK_HOME:
		TextHome( (TEXT *)(TextItem->Variable) );
		break;
	case SDLK_END:
		TextEnd( (TEXT *)(TextItem->Variable) );
		break;
	case SDLK_RETURN:
	case UP_MOUSE:
	case DOWN_MOUSE:
	case SDLK_UP:
	case SDLK_DOWN:
		TextEnter( TextItem );
		done = true;
		break;
	case SDLK_ESCAPE:
		TextCancel( (TEXT *)(TextItem->Variable) );
		done = true;
		break;
	case SDLK_SPACE:
		TextType( (TEXT *)(TextItem->Variable), ' ' );
		break;
	default:
		if ( Key )
		{
			char * c = (char*)key_char( Key );
			if ( c && strlen(c) == 1)
				TextType( (TEXT *)(TextItem->Variable), *c );
		}
	}

	// if we are doing text editing on the VDU, reformat if any key was pressed (except return)
	if ((MenuState == MENUSTATE_Text2) && Key && !done)
	{
		GetVduTextFormattingInfo ( t );
	}

	// TODO is this right ?
	//      will probably need to support SDL_TextInputEvent
#ifndef __3DS__
	if(done)
		SDL_StopTextInput();
#endif

	return !done;
}


void ProcessSelect( int Key )
{

	/* should we process ? */
	if (StackStatus != DISC_NOTHING)
		return;

	/*********************\
	|
	| Key Definitions
	|
	\*********************/


	if
		(
			CurrentMenuItem->Variable &&
			(
			   ( CurrentMenuItem->FuncSelect == SelectKey ) ||
			   ( CurrentMenuItem->FuncSelect == SelectFlatMenuKey )
			)
			)
	{

		/* delete, backspace, right click */
		if ( Key == SDLK_DELETE || Key == SDLK_BACKSPACE ){

			/* reset the key to nothing */
			*(VirtualKeycode *)(CurrentMenuItem->Variable) = (VirtualKeycode) 0;

			/* */
			if ( CurrentMenuItem->FuncSelect == SelectFlatMenuKey )
				CheckKeysForChanges();

		}

		return; /* finish key definitions */
	}



	/************************\
	|
	| Selection & Navigation
	|
	\************************/

	/* cursor up */
	if ( Key == SDLK_UP || Key == UP_MOUSE )
		CursorUp();

	/* cursor down */
	else if ( Key == SDLK_DOWN || Key == DOWN_MOUSE )

		CursorDown();

	/* cursor left */
	else if ( Key == SDLK_LEFT )
	{

		/* if were acting on a selection list */

		if (
			(CurrentMenuItem->FuncSelect == SelectFlatMenuToggle)
			)
		{

			if
				(
					  (CurrentMenuItem->Variable && *(bool *)(CurrentMenuItem->Variable)) &&
					  CurrentMenuItem->FuncSelect
					)
			{
				CurrentMenuItem->FuncSelect( CurrentMenuItem );
				PlayCursorSfx();
			}

		}
		else

			CursorLeft();

	}

	/* cursor left */
	else if ( Key == SDLK_RIGHT  )
	{

		/* if were acting on a selection list */

		if (
			(CurrentMenuItem->FuncSelect == SelectFlatMenuToggle)
			)
		{

			if (  CurrentMenuItem->Variable &&
				  !*(bool *)(CurrentMenuItem->Variable) &&
				  CurrentMenuItem->FuncSelect )
			{
				CurrentMenuItem->FuncSelect( CurrentMenuItem );
				PlayCursorSfx();
			}

		}
		else

			CursorRight();

	}

	/* cursor first */
	else if ( Key == SDLK_HOME )

		CursorHome();

	/* cursor last */
	else if ( Key == SDLK_END )

		CursorEnd();

	/* go back */
	/* escape, right click */
	else if ( Key == SDLK_ESCAPE || Key == RIGHT_MOUSE )

		MenuBack();

	/* select */
	/* enter, left mouse */
	else if ( Key == SDLK_RETURN || Key == LEFT_MOUSE || Key == MIDDLE_MOUSE )
	{

		/* perform the menu's callback */
		if ( CurrentMenuItem->FuncSelect )
			CurrentMenuItem->FuncSelect( CurrentMenuItem );

	}
	else
	{

		/* move to position which starts with the letter you just hit */
		if ( Key )
		{
			char *c;
			c = (char *) key_name( Key );
			if ( c && strlen( c ) == 1 )
				CursorSearch( SearchKey( *c ) );
		}
	}
}

bool ProcessDifficultySet ( int Key )
{
	bool done = false;

	if ( StackStatus != DISC_NOTHING )
		return !done;

	switch(Key)
	{
	case UP_MOUSE:
	case SDLK_UP:
		CursorUp();
		done = true;
		break;

	case DOWN_MOUSE:
	case SDLK_DOWN:
		CursorDown();
		done = true;
		break;

	case SDLK_LEFT:
		StackMode = DISC_MODE_ONE;
		StackStatus = DISC_EXPAND;
		DifficultyDir = RotateDisc::DifficultyBack;
		DifficultyLevel--;
		if( DifficultyLevel < DIFF_Easy )
			DifficultyLevel = DIFF_Vhard;
		break;
	case SDLK_RIGHT:
		StackMode = DISC_MODE_ONE;
		StackStatus = DISC_EXPAND;
		DifficultyDir = RotateDisc::DifficultyForward;
		DifficultyLevel++;
		if( DifficultyLevel > DIFF_Vhard )
			DifficultyLevel = DIFF_Easy;
		break;
		break;
	case SDLK_HOME:
		CursorHome();
		done = true;
		break;
	case SDLK_END:
		done = true;
		CursorEnd();
		break;
	case SDLK_ESCAPE:
		MenuBack();
		done = true;
		break;
	default:
		if ( Key )
		{
			char *c;

			c = (char *) key_name( Key );
			if ( c && strlen( c ) == 1 )
			{
				CursorSearch( SearchKey( *c ) );
			}
			done = true;
		}
		break;
	}

	return !done;
}


/*===================================================================
	Procedure	:		Processes biker list, auto selects highlighted item and redraws biker char and text
	Input		:		key pressed
	Output		:		bool - indicates when biker list is no longer being used
===================================================================*/
bool ProcessBikerList ( int Key )
{
	bool done, redraw;
	int current;

	done = false;
	redraw = false;

	switch(Key)
	{
	case SDLK_LEFT:
		PlayCursorSfx();
		//make selected item 1 to the left
		current = BikeList.selected_item;
		do {
			SelectListPrev( &BikeList );
		} while ( BikeList.selected_item > 0 && !CanSelectBike[ BikeList.selected_item ] );
		if ( !CanSelectBike[ BikeList.selected_item ] )
			BikeList.selected_item = current;
		BikeList.selected_item = ValidBikeSelected( BikeList.selected_item );
		if (current != BikeList.selected_item)
		{
			ExitBikeSelection(nullptr);
			redraw = true;
		}
		break;
	case SDLK_RIGHT:
		PlayCursorSfx();

		//make selected item 1 to the right
		current = BikeList.selected_item;
		do {
			SelectListNext( &BikeList );
		} while ( BikeList.selected_item < BikeList.items - 1 && !CanSelectBike[ BikeList.selected_item ] );
		if ( !CanSelectBike[ BikeList.selected_item ] )
			BikeList.selected_item = current;
		BikeList.selected_item = ValidBikeSelected( BikeList.selected_item );
		if (current != BikeList.selected_item)
		{
			ExitBikeSelection(nullptr);
			redraw = true;
		}
		break;
	case SDLK_RETURN:
		done = true;
		MenuBack();
		break;
	case SDLK_ESCAPE:
		done = true;
		MenuBack();
		break;
	}

	if (redraw)
	{
		LastMenu = CurrentMenu;	// because we are not actually changing menus,
		// but we still want to clear this menu
		VduClear();
		OldSelectedBike = BikeList.selected_item;
		ProcessVduItems(CurrentMenu);
	}

	return !done;
}

bool ProcessSavedGameList( int Key )
{
	bool done, redraw;
	int current;

	done = false;
	redraw = false;

	switch(Key)
	{
	case SDLK_LEFT:
		PlayCursorSfx();

		current = LoadSavedGameList.selected_item;
		SelectListPrev( &LoadSavedGameList );
		if (current != LoadSavedGameList.selected_item)
		{
			redraw = true;
		}
		break;
	case SDLK_RIGHT:
		PlayCursorSfx();

		current = LoadSavedGameList.selected_item;
		SelectListNext( &LoadSavedGameList );
		if (current != LoadSavedGameList.selected_item)
		{
			redraw = true;
		}
		break;
	case SDLK_RETURN:
		done = true;
		TitleLoadGame( nullptr );
		break;
	case SDLK_ESCAPE:
		done = true;
		MenuBack();
		break;
	}

	if (redraw)
	{
		GetSavedGameData();
		LastMenu = CurrentMenu;	// because we are not actually changing menus,
		// but we still want to clear this menu
		VduClear();
		ProcessVduItems(CurrentMenu);
	}

	return !done;
}

/*===================================================================
	Procedure	:		Processes the player list - auto selects highlighted item,
						and draws corresponding biker character.
	Input		:		key pressed...
	Output		:		bool - indicates when player list is no longer being used.
===================================================================*/
bool ProcessPlayerList ( int Key )
{
	bool done, redraw;
	char old_bike_name[16];

	done = false;
	redraw = false;

	copy_string(old_bike_name, sizeof( old_bike_name ), bike_name);

	switch(Key)
	{

	case UP_MOUSE:
	case SDLK_UP:
		//make selected item 1 up
		PlayCursorSfx();
		SelectListPrev( &PilotList );
		redraw = true;
		break;
	case DOWN_MOUSE:
	case SDLK_DOWN:
		//make selected item 1 down
		PlayCursorSfx();
		SelectListNext( &PilotList );
		redraw = true;
		break;
	case SDLK_RETURN:
		done = true;
		redraw = true;
		MenuBack();
		break;
	case SDLK_ESCAPE:
		done = true;
		redraw = true;
		MenuBack();
		break;
	case SDLK_PAGEDOWN:
		PlayCursorSfx();
		SelectListNextPage( &PilotList );
		redraw = true;
		break;
	case SDLK_PAGEUP:
		PlayCursorSfx();
		SelectListPrevPage( &PilotList );
		redraw = true;
		break;
	case SDLK_HOME:
		PlayCursorSfx();
		SelectListHome( &PilotList );
		redraw = true;
		break;
	case SDLK_END:
		PlayCursorSfx();
		SelectListEnd( &PilotList );
		redraw = true;
		break;
	case SDLK_DELETE:
		if ( PilotList.FuncDelete )
		{
			if ( PilotList.selected_item >= 0 && PilotList.selected_item < PilotList.items
				&& !PilotList.FuncDelete( &PilotList, PilotList.selected_item ) )
			{
				PlaySfx( SFX_Error, 1.0F );
			}
			redraw = true;
		}
		break;
	default:
		if ( Key )
		{
			char *c;
			c = (char *) key_name( Key );
			if ( c && strlen( c ) == 1 )
			{
				SelectListSearch( &PilotList, SearchKey( *c ) );
				redraw = true;
				PlayCursorSfx();
			}
		}
		break;
	}

	if (redraw)
	{
		SelectPilot(CurrentMenuItem);
		if (strcmp(old_bike_name, bike_name))	// if bike name has changed....
		{

			ShowHoloModel( HoloModelLookup[ SelectedBike ] );

		}

		KillBikeChar( nullptr );
		LoadBikeChar( &BikeCharItem );

	}


	return !done;
}

bool ProcessWeaponOrder ( int Key )
{
	bool done, redraw;
	HighlightType highlighttype;
	int temp, oldselectedweapon, i;

	done = false;
	redraw = false;

	switch(Key)
	{
	case DOWN_MOUSE:
	case SDLK_DOWN:
		PlayCursorSfx();
		oldselectedweapon = SelectedWeapon;

		if (WeaponOrderStatus == WEAPON_ChoosingSecond)
		{
			// if currently at bottom of used list...
			if (SelectedWeapon == MaxWeapons - Num_Unused_Weapons - 1)
			{
				Num_Unused_Weapons++;
				redraw = true;
			}else
			{
				// if last item...
				if (SelectedWeapon == MaxWeapons - 1)
				{
					// if no weapons in unused list...
					if (Num_Unused_Weapons == 0)
						Num_Unused_Weapons++;
					redraw = true;
				}else
				{
					// swap current weapon with one below...
					temp = WeaponList[SelectedWeapon];
					WeaponList[SelectedWeapon] = WeaponList[SelectedWeapon + 1];
					WeaponList[SelectedWeapon + 1] = temp;
					redraw = true;

					SelectedWeapon++;
				}
			}
		}else
		// choosing first weapon...
		{
			// if not last weapon...
			if (SelectedWeapon != MaxWeapons - 1)
				SelectedWeapon++;
		}

		// move cursor if necessary...
		if (oldselectedweapon != SelectedWeapon)
		{
			WeaponItem->TextInfo[oldselectedweapon]->highlight = false;
			highlighttype = WeaponItem->TextInfo[oldselectedweapon]->highlighttype;
			WeaponItem->TextInfo[SelectedWeapon]->highlight = true;
			WeaponItem->TextInfo[SelectedWeapon]->highlighttype = highlighttype;
		}
		break;

	case UP_MOUSE:
	case SDLK_UP:
		PlayCursorSfx();
		oldselectedweapon = SelectedWeapon;

		if (WeaponOrderStatus == WEAPON_ChoosingSecond)
		{
			// if currently at top of unused list...
			if (SelectedWeapon == MaxWeapons - Num_Unused_Weapons)
			{
				Num_Unused_Weapons--;
				redraw = true;
			}else
			{
				// if first item...
				if (SelectedWeapon == 0)
				{
					// if no weapons in used list...
					if (Num_Unused_Weapons == MaxWeapons)
						Num_Unused_Weapons--;
					redraw = true;
				}else
				{
					// swap current weapon with one above...
					temp = WeaponList[SelectedWeapon];
					WeaponList[SelectedWeapon] = WeaponList[SelectedWeapon - 1];
					WeaponList[SelectedWeapon - 1] = temp;
					redraw = true;

					SelectedWeapon--;
				}
			}
		}else
		// choosing first weapon...
		{
			// if not first weapon...
			if (SelectedWeapon != 0)
				SelectedWeapon--;
		}

		// move cursor if necessary...
		if (oldselectedweapon != SelectedWeapon)
		{
			WeaponItem->TextInfo[oldselectedweapon]->highlight = false;
			highlighttype = WeaponItem->TextInfo[oldselectedweapon]->highlighttype;
			WeaponItem->TextInfo[SelectedWeapon]->highlight = true;
			WeaponItem->TextInfo[SelectedWeapon]->highlighttype = highlighttype;
		}
		break;
	case SDLK_LEFT:
		PlayCursorSfx();
		// if currently in unused list...
		if (SelectedWeapon >= MaxWeapons - Num_Unused_Weapons)
		{
			oldselectedweapon = SelectedWeapon;

			if (WeaponOrderStatus == WEAPON_ChoosingSecond)
			{
				// if at top of unused list...
				if (SelectedWeapon == MaxWeapons - Num_Unused_Weapons)
				{
					Num_Unused_Weapons--;
					redraw = true;
					SelectedWeapon++;
					if (SelectedWeapon > MaxWeapons - 1)
						SelectedWeapon = MaxWeapons - 1;
				}else
				{
					temp = WeaponList[SelectedWeapon];
					for (i = SelectedWeapon; i > MaxWeapons - Num_Unused_Weapons; i--)
					{
						WeaponList[i] = WeaponList[i - 1];

					}
					WeaponList[i] = temp;
					Num_Unused_Weapons--;
					redraw = true;
				}
				// return to choosing first weapon...
				WeaponItem->TextInfo[SelectedWeapon]->highlighttype = HighlightType::Pulsing;
				WeaponItem->TextInfo[oldselectedweapon]->highlighttype = HighlightType::Pulsing;
				WeaponOrderStatus = WEAPON_ChoosingFirst;
			}else
			{
				// if there are items in the used list...
				if (Num_Unused_Weapons < MaxWeapons)
					SelectedWeapon = MaxWeapons - Num_Unused_Weapons - 1;
			}

			// move cursor if necessary...
			if (oldselectedweapon != SelectedWeapon)
			{
				WeaponItem->TextInfo[oldselectedweapon]->highlight = false;
				highlighttype = WeaponItem->TextInfo[oldselectedweapon]->highlighttype;
				WeaponItem->TextInfo[SelectedWeapon]->highlight = true;
				WeaponItem->TextInfo[SelectedWeapon]->highlighttype = highlighttype;
			}
		}
		break;
	case SDLK_RIGHT:
		PlayCursorSfx();
		// if currently in used list...
		if (SelectedWeapon < MaxWeapons - Num_Unused_Weapons)
		{
			oldselectedweapon = SelectedWeapon;

			if (WeaponOrderStatus == WEAPON_ChoosingSecond)
			{
				// if at bottom of used list...
				if (SelectedWeapon == MaxWeapons - Num_Unused_Weapons - 1)
				{
					Num_Unused_Weapons++;
					redraw = true;
					SelectedWeapon--;
					if (SelectedWeapon < 0)
						SelectedWeapon = 0;
				}else
				{
					temp = WeaponList[SelectedWeapon];
					for (i = SelectedWeapon; i < MaxWeapons - 1 - Num_Unused_Weapons; i++)
					{
						WeaponList[i] = WeaponList[i + 1];

					}
					WeaponList[i] = temp;
					Num_Unused_Weapons++;
					redraw = true;
				}
				// return to choosing first weapon...
				WeaponItem->TextInfo[SelectedWeapon]->highlighttype = HighlightType::Pulsing;
				WeaponItem->TextInfo[oldselectedweapon]->highlighttype = HighlightType::Pulsing;
				WeaponOrderStatus = WEAPON_ChoosingFirst;
			}else
			{
				// if there are items in the unused list...
				if (Num_Unused_Weapons > 0)
					SelectedWeapon = MaxWeapons - Num_Unused_Weapons;
			}

			// move cursor if necessary...
			if (oldselectedweapon != SelectedWeapon)
			{
				WeaponItem->TextInfo[oldselectedweapon]->highlight = false;
				highlighttype = WeaponItem->TextInfo[oldselectedweapon]->highlighttype;
				WeaponItem->TextInfo[SelectedWeapon]->highlight = true;
				WeaponItem->TextInfo[SelectedWeapon]->highlighttype = highlighttype;
			}
		}
		break;
	case SDLK_RETURN:
		if (WeaponOrderStatus == WEAPON_ChoosingFirst)
		{
			WeaponItem->TextInfo[SelectedWeapon]->highlighttype = HighlightType::Static;
			WeaponOrderStatus = WEAPON_ChoosingSecond;
		}else
		{
			WeaponItem->TextInfo[SelectedWeapon]->highlighttype = HighlightType::Pulsing;
			WeaponOrderStatus = WEAPON_ChoosingFirst;
		}
		break;
	case SDLK_ESCAPE:
		done = true;
		MenuBack();
		break;
	}

	if (redraw)
		DrawGeneralWeaponText(WeaponItem);

	return !done;
}

bool ProcessLevelList ( int Key )
{
	bool done, redraw;
	int current;

	done = false;
	redraw = false;

	switch(Key)
	{
	case SDLK_LEFT:
		PlayCursorSfx();
		//make selected item 1 to the left
		current = LevelList.selected_item;
		SelectListPrev( &LevelList );
		if (current != LevelList.selected_item)
			redraw = true;
		break;
	case SDLK_RIGHT:
		PlayCursorSfx();
		//make selected item 1 to the right
		current = LevelList.selected_item;
		SelectListNext( &LevelList );
		if (current != LevelList.selected_item)
			redraw = true;
		break;
	case SDLK_RETURN:
		if ( MenuState == MENUSTATE_SelectLevelQuick )
		{
			if ( CurrentMenu != &MENU_NEW_CreateGame )
			{
				MenuState = MENUSTATE_SelectLevelSlow;
				MenuChange ( &SlowLevelSelectItem );
			}
		}else
		{
			done = true;
			MenuBack();
		}
		break;
	case SDLK_ESCAPE:
		done = true;
		MenuBack();
		break;

	case UP_MOUSE:
	case SDLK_UP:
		if (MenuState == MENUSTATE_SelectLevelQuick)
		{
			CursorUp();
			done = true;
		}
		break;
	case DOWN_MOUSE:
	case SDLK_DOWN:
		if (MenuState == MENUSTATE_SelectLevelQuick)
		{
			CursorDown();
			done = true;
		}
		break;
	default:
		if ( Key )
		{
			char *c;

			current = LevelList.selected_item;
			c = (char *) key_name( Key );
			if ( c && strlen( c ) == 1 )
			{
				SelectListSearch( &LevelList, SearchKey( *c ) );
			}
			if (current != LevelList.selected_item)
			{
				PlayCursorSfx();
				redraw = true;
			}
		}
		break;
	}

	if( MyGameStatus != STATUS_Normal && MyGameStatus != STATUS_SinglePlayer )
		NewLevelNum = LevelList.selected_item;

	if (redraw)
	{
		if (MenuState == MENUSTATE_SelectLevelSlow)
		{
			LastMenu = CurrentMenu;	// because we are not actually changing menus,
			// but we still want to clear this menu
			LoadLevelText( nullptr );
			VduClear();
			ProcessVduItems(CurrentMenu);
		}
		LoadLevelText( nullptr );
	}

	return !done;
}

void MenuItemSelect( MENUITEM * item )
{
	if(!item)
		return;
	if( ! (item->highlightflags & TEXTFLAG_AutoSelect))
		return;
	item->FuncSelect(item);
}

void MenuProcess()
{
	int i;
	int Key;

	if( CurrentMenu && CurrentMenuItem )
		JustExitedMenu = true;

	// used for flashing text
	Pulse += framelag/60.0F;
	if (Pulse > 1.0F)
		Pulse -= (float)floorf((double)Pulse);

	// TODO - need to handle MENU_NEW_Error

#ifdef __3DS__
	/* The text entry SelectText asked for has closed: type its text into the
	 * field (through TextType, so the field's filter and length limit apply)
	 * and finish the field as a keyboard's RETURN or ESCAPE would. Only the
	 * result for this field's own request is taken. */
	if ( g_text_request.wanted( g_text_request.ticket() ) )
	{
		char typed[ MAXTEXTMSG ];
		bool accepted;
		if ( platform_text_input_result( g_text_request.ticket(), typed, sizeof( typed ), &accepted ) )
		{
			g_text_request.clear();
			TEXT *t = (TEXT *)TextItem->Variable;
			if ( accepted )
			{
				TextClear( t );
				for ( const char *c = typed; *c; c++ )
					TextType( t, *c );
			}
			input_buffer_reset();
			input_buffer[ input_buffer_count++ ] = accepted ? SDLK_RETURN : SDLK_ESCAPE;
		}
	}
#endif

	for( i = 0 ; i < input_buffer_count ; i++ )
	{
		Key = input_buffer[i];

		//
		CheckCheats( Key );

		// if last key pressed exited from menu system
		// do not process any more keys
		if ( !CurrentMenu )
			goto end;

		//  set global to define if we are in a title room
		switch ( MyGameStatus )
		{
		case	STATUS_StartingMultiplayer:
		case	STATUS_GetPlayerNum:
		case	STATUS_Title:
		case	STATUS_BetweenLevels:
		case	STATUS_StartingSinglePlayer:
			InTitleRoom = true;
			break;
		default:
			InTitleRoom = false;
		}

		// no menu processing done while loading...
		switch ( MyGameStatus )
		{
		case STATUS_WaitingToStartSinglePlayer:
		case STATUS_WaitingToStartMultiPlayerHost:
		case STATUS_WaitingToStartMultiPlayerClient:
		case STATUS_WaitingToStartTeamGame:
			goto end;
			break;
		}

		if(!Key)
			goto end;

		switch( Key )
		{
		case SDLK_RETURN:
			{
				if ( InTitleRoom )
				{
					// if were looking at the discs
					if ( CameraStatus == CAMERA_AtDiscs )
						PlaySfx( SFX_SelectStackOption, 1.0F );
					else
						PlaySfx( SFX_VidText, 1.0F );
				}
				else
				{
					PlaySfx( SFX_VidText, 1.0F );
				}
			}
			break;
		}

		switch ( MenuState )
		{
		case MENUSTATE_SelectKeydef:
			if ( !ProcessSelectKeydef( Key ) )
				MenuState = MENUSTATE_Select;
			break;


		case MENUSTATE_Keydef:
			if ( !ProcessDefKey( Key ) )
				MenuState = MENUSTATE_SelectKeydef;
			break;


		case MENUSTATE_Keydef2:
			if ( !ProcessDefKey( Key ) )
			{
				MenuState = MENUSTATE_SelectKeydef;
				CheckKeysForChanges();
				CurrentMenuItem->TextInfo[0]->highlighttype = HighlightType::Pulsing;
			}
			break;


		case MENUSTATE_Slider:
			if ( !ProcessSlider( Key ) )
				MenuState = MENUSTATE_Select;
			break;


		case MENUSTATE_Slider2:
			if ( !ProcessSlider2( Key ) )
				MenuState = MENUSTATE_Select;
			break;


		case MENUSTATE_List:
			/* process text list keys */
			if ( !ProcessList( Key ) )
			{
				if ( CurrentMenuItem &&
					(!(CurrentMenuItem->highlightflags & TEXTFLAG_AutoSelect)) )
				{
					CurrentList = nullptr;
					MenuState = MENUSTATE_Select;
					if (PreListMenu == CurrentMenu)
						CurrentMenuItem = PreListItem;
					CurrentListItem = nullptr;
				}
			}
			break;


		case MENUSTATE_Text:
			if ( !ProcessText( Key ) )
			{
				MenuState = MENUSTATE_Select;
				if (CurrentMenu && (CurrentMenuItem->highlightflags & TEXTFLAG_AutoSelect))	// safe to assume only menu item if autoselected
				{
					MenuBack();
				}
			}
			break;


		case MENUSTATE_Text2:
			if ( !ProcessText( Key ) )
			{
				MenuState = MENUSTATE_Select;
				CurrentMenuItem->TextInfo[0]->highlighttype = HighlightType::Pulsing;
				if (CurrentMenu && (CurrentMenuItem->highlightflags & TEXTFLAG_AutoSelect))	// safe to assume only menu item if autoselected
				{
					MenuBack();
				}
			}
			break;


		case MENUSTATE_SelectBiker:
			if ( !ProcessBikerList ( Key ) )
			{	MenuState = MENUSTATE_Select;
			}
			break;


		case MENUSTATE_SelectSavedGame:
			if ( !ProcessSavedGameList ( Key ) )
			{	MenuState = MENUSTATE_Select;
			}
			break;


		case MENUSTATE_SelectPlayer:
			if ( !ProcessPlayerList ( Key ) )
			{	MenuState = MENUSTATE_Select;
			}
			break;


		case MENUSTATE_WeaponOrder:
			if ( !ProcessWeaponOrder ( Key ) )
			{	MenuState = MENUSTATE_Select;
			}
			break;


		case MENUSTATE_SelectLevelQuick:
		case MENUSTATE_SelectLevelSlow:
			if ( !ProcessLevelList ( Key ) )
				MenuState = MENUSTATE_Select;
			break;

		case MENUSTATE_DifficultySet:
			if ( !ProcessDifficultySet ( Key ) )
				MenuState = MENUSTATE_Select;
			break;


		case MENUSTATE_Select:
			ProcessSelect( Key );
			[[fallthrough]];	// the auto-select step runs here too

		default:
			MenuItemSelect(CurrentMenuItem);
			break;

		} // menustate switch
	} // for each buffered input

	end:

	CheckMenuTimer();
	ProcessMenuFlashText();

	if( InTitleRoom )
		SetVolumeLevels();
}

//#pragma optimize( "", off )
