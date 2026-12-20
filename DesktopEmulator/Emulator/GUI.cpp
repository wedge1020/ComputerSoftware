// *****************************************************************************
    // include console logic headers
    #include "ConsoleLogic/V32Console.hpp"
    
    // include infrastructure headers
    #include "DesktopInfrastructure/FilePaths.hpp"
    #include "DesktopInfrastructure/Logger.hpp"
    
    // include emulator headers
    #include "GUI.hpp"
    #include "EmulatorControl.hpp"
    #include "GamepadsInput.hpp"
    #include "VideoOutput.hpp"
    #include "AudioOutput.hpp"
    #include "Texture.hpp"
    #include "Savestates.hpp"
    #include "Globals.hpp"
    #include "Settings.hpp"
    #include "Languages.hpp"
    
    // include C/C++ headers
    #include <time.h>               // [ ANSI C ] Time and date
    #include <stdexcept>            // [ C++ STL ] Exceptions
    #include <vector>               // [ C++ STL ] Vectors
    #include <cctype>               // [ ANSI C ] Character types
    
    // include osdialog headers
    #include <osdialog/osdialog.h>  // [ Dear ImGui ] Main header
    
    // include libpng headers
    #include <png.h>                // [ libpng ] Main header
    
    // include imgui headers
    #include <imgui/imgui.h>                // [ Dear ImGui ] Main header
    #include <imgui/imgui_impl_sdl.h>       // [ Dear ImGui ] SDL2 backend header
    #include <imgui/imgui_impl_opengl3.h>   // [ Dear ImGui ] OpenGL 3 backend header
    
    // detection of Windows
    #if defined(__WIN32__) || defined(_WIN32) || defined(_WIN64)
      #define WINDOWS_OS
    #endif
    
    // declare used namespaces
    using namespace std;
    using namespace V32;
// *****************************************************************************


// =============================================================================
//      WRAPPERS TO LOAD AND SAVE FILES
// =============================================================================
// these are just wrappers to use the dialog functions
// in OSDialog's library and adapt them to our own use


string GetLoadFilePath( const char* Filters, const std::string& Directory = EmulatorFolder )
{
    // pause emulation at window events to
    // ensure sound is restored after them
    bool WasRunning = Emulator.IsPowerOn() && !Emulator.IsPaused();
    
    if( WasRunning )
      Emulator.Pause();
    
    // show the dialog with the requested filter
    osdialog_filters* ParsedFilters = osdialog_filters_parse( Filters );
    char* FilePath = osdialog_file( OSDIALOG_OPEN, Directory.c_str(), "", ParsedFilters );
    osdialog_filters_free( ParsedFilters );
    
    // resume emulation if needed
    if( WasRunning )
      Emulator.Resume();
    
    // when cancelled, return empty string
    if( !FilePath )
      return "";
    
    // we need to save the result in a string
    string Result = FilePath;
    free( FilePath );
    return Result;
}

// -----------------------------------------------------------------------------

string GetSaveFilePath( const char* Filters, const std::string& Directory = EmulatorFolder )
{
    // pause emulation at window events to
    // ensure sound is restored after them
    bool WasRunning = Emulator.IsPowerOn() && !Emulator.IsPaused();
    
    if( WasRunning )
      Emulator.Pause();
    
    // show the dialog with the requested filter
    osdialog_filters* ParsedFilters = osdialog_filters_parse( Filters );
    char* FilePath = osdialog_file( OSDIALOG_SAVE, Directory.c_str(), "", ParsedFilters );
    osdialog_filters_free( ParsedFilters );
    
    // resume emulation if needed
    if( WasRunning )
      Emulator.Resume();
    
    // when cancelled, return empty string
    if( !FilePath )
      return "";
    
    // we need to save the result in a string
    string Result = FilePath;
    free( FilePath );
    return Result;
}


// =============================================================================
//      DELAYED MESSAGE BOX FUNCTIONS
// =============================================================================
// these are needed because in full screen, showing a
// regular message box may blocks the program. This is
// avoided by waiting until the frame finishes drawing

bool MessageBoxPending = false;
Uint32 MessageBoxFlags;
char MessageBoxTitle[ 128 ];
char MessageBoxMessage[ 2048 ];

// -----------------------------------------------------------------------------

void DelayedMessageBox( Uint32 Flags, const char *Title, const char *Message )
{
    MessageBoxPending = true;
    MessageBoxFlags = Flags;
    strncpy( MessageBoxTitle, Title, sizeof(MessageBoxTitle)-1 );
    strncpy( MessageBoxMessage, Message, sizeof(MessageBoxMessage)-1 );
}

// -----------------------------------------------------------------------------

void ShowDelayedMessageBox()
{
    if( !MessageBoxPending )
      return;
    
    // check current state to restore later
    bool WasFullScreen = Video.IsFullScreen();
    bool WasRunning = Emulator.IsPowerOn() && !Emulator.IsPaused();
    
    if( WasRunning )
      Emulator.Pause();
    
    if( WasFullScreen )
    {
        SetWindowZoom( 2 );
        SDL_GL_SwapWindow( Video.GetWindow() );
    }
    
    SDL_ShowSimpleMessageBox( MessageBoxFlags, MessageBoxTitle, MessageBoxMessage, nullptr );
    MessageBoxPending = false;
    
    // restore previous state if needed
    if( WasFullScreen )
    {
        SetFullScreen();
        SDL_GL_SwapWindow( Video.GetWindow() );
    }
    
    if( WasRunning )
      Emulator.Resume();
}

// -----------------------------------------------------------------------------

void CancelDelayedMessageBox()
{
    MessageBoxPending = false;
}


// =============================================================================
//      ADDITIONAL GUI FUNCTIONS
// =============================================================================
// these are some more complex GUI functionalities that
// are better understood as their own separate functions


void SetWindowZoom( int ZoomFactor )
{
    LOG( "Setting window zoom x" + to_string(ZoomFactor) );
    
    // pause emulation at window events to
    // ensure sound is restored after them
    bool WasRunning = Emulator.IsPowerOn() && !Emulator.IsPaused();
    
    if( WasRunning )
      Emulator.Pause();
    
    // set the zoom
    Video.SetWindowZoom( ZoomFactor );
    
    // scale ImGui
    ImGui::GetIO().FontGlobalScale = Video.GetWindowZoom();
    
    // resume emulation if needed
    if( WasRunning )
      Emulator.Resume();
}

// -----------------------------------------------------------------------------

void SetFullScreen()
{
    LOG( "Setting fullscreen" );
    
    // pause emulation at window events to
    // ensure sound is restored after them
    bool WasRunning = Emulator.IsPowerOn() && !Emulator.IsPaused();
    
    if( WasRunning )
      Emulator.Pause();
    
    // set full screen
    Video.SetFullScreen();
    
    // scale ImGui
    ImGui::GetIO().FontGlobalScale = Video.GetRelativeWindowWidth();
    
    // resume emulation if needed
    if( WasRunning )
      Emulator.Resume();
}

// -----------------------------------------------------------------------------

void SaveScreenshot( const string& FilePath )
{
    LOG( "Saving a screenshot" );
    
    // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
    // STEP 1: Read the contents of the framebuffer object
    // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
    
    // allocate space for the image
    uint8_t* Pixels =  new uint8_t[ 4 * Constants::ScreenWidth * Constants::ScreenHeight ];
    uint8_t** RowPointers = new uint8_t*[ Constants::ScreenHeight ];
    
    // images on framebuffer are rendered inverted in Y, so
    // we invert the order of rows to reflect it back to normal
    for( int y = 0; y < Constants::ScreenHeight; y++ )
      RowPointers[ (Constants::ScreenHeight-1) - y ] = &Pixels[ 4 * Constants::ScreenWidth * y ];
      
    // dump content of framebuffer
    glBindFramebuffer( GL_FRAMEBUFFER, Video.GetFramebufferID() );
    glReadBuffer( GL_COLOR_ATTACHMENT0 );
    glReadPixels( 0, 0, Constants::ScreenWidth, Constants::ScreenHeight, GL_RGBA, GL_UNSIGNED_BYTE, Pixels );
    
    // unbind framebuffer, since this function is called from GUI
    glBindFramebuffer( GL_FRAMEBUFFER, 0 );
    
    // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
    // STEP 2: Save those contents in PNG format
    // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
    
    // open output file
    FILE *PNGFile = fopen( FilePath.c_str(), "wb" );
    
    if( !PNGFile )
      THROW( "Cannot open output file" );
    
    // initialize PNG functions
    png_struct* PNGHandler = png_create_write_struct( PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr );
    
    if( !PNGHandler )
      THROW( "Cannot create PNG handler" );

    png_info* PNGInfo = png_create_info_struct( PNGHandler );
    
    if( !PNGInfo )
      THROW( "Cannot write PNG information" );

    // define a callback function expected by libpng for error handling
    if( setjmp( png_jmpbuf(PNGHandler) ) )
      THROW( "Cannot initialize PNG error handling" );
      
    // begin writing
    png_init_io( PNGHandler, PNGFile );

    // define output as 8bit depth in RGBA format
    png_set_IHDR
    (
        PNGHandler,
        PNGInfo,
        Constants::ScreenWidth,
        Constants::ScreenHeight,
        8,
        PNG_COLOR_TYPE_RGBA,
        PNG_INTERLACE_NONE,
        PNG_COMPRESSION_TYPE_DEFAULT,
        PNG_FILTER_TYPE_DEFAULT
    );
    
    // write basic image info
    png_write_info( PNGHandler, PNGInfo );
    
    // write the actual pixel data for all rows
    png_write_image( PNGHandler, RowPointers );
    
    // end writing
    png_write_end( PNGHandler, nullptr );
    
    // clean-up
    fclose( PNGFile );
    png_destroy_write_struct( &PNGHandler, &PNGInfo );
    
    delete [] Pixels;
    delete [] RowPointers;
}

// -----------------------------------------------------------------------------

void AddRecentCartridgePath( const string& CartridgePath )
{
    // avoid duplicates
    RecentCartridgePaths.remove( CartridgePath );
    RecentCartridgePaths.push_front( CartridgePath );
    
    // keep a maximum of 5 items
    while( RecentCartridgePaths.size() > 5 )
      RecentCartridgePaths.pop_back();
}

// -----------------------------------------------------------------------------

void AddRecentMemoryCardPath( const string& MemoryCardPath )
{
    // avoid duplicates
    RecentMemoryCardPaths.remove( MemoryCardPath );
    RecentMemoryCardPaths.push_front( MemoryCardPath );
    
    // keep a maximum of 5 items
    while( RecentMemoryCardPaths.size() > 5 )
      RecentMemoryCardPaths.pop_back();
}

// -----------------------------------------------------------------------------

void CheckCartridgePaths()
{
    for( auto Position = RecentCartridgePaths.begin(); Position != RecentCartridgePaths.end(); Position++ )
      if( !FileExists( *Position ) )
        Position = RecentCartridgePaths.erase( Position );
        
    // keep a maximum of 5 items
    while( RecentCartridgePaths.size() > 5 )
      RecentCartridgePaths.pop_back();
}

// -----------------------------------------------------------------------------

void CheckMemoryCardPaths()
{
    for( auto Position = RecentMemoryCardPaths.begin(); Position != RecentMemoryCardPaths.end(); Position++ )
      if( !FileExists( *Position ) )
        Position = RecentMemoryCardPaths.erase( Position );
    
    // keep a maximum of 5 items
    while( RecentMemoryCardPaths.size() > 5 )
      RecentMemoryCardPaths.pop_back();
}

// -----------------------------------------------------------------------------

// determine the path of the memory card corresponding to a given,
// game file, taking into account the emulator's card directory
// (this is only used when memory card handling is set to automatic)
string GetAutomaticMemoryCardPath( const string& CartridgePath )
{
    // step 1: determine the emulator's card folder
    string CardsFolder = EmulatorFolder + "Cards";
    
    // step 2: isolate file name and replace extension
    string CartridgeFileName = GetPathFileName( CartridgePath );
    LOG( "CartridgePath = \"" + CartridgePath );
    LOG( "CartridgeFileName = \"" + CartridgeFileName );
    string CardFileName = ReplaceFileExtension( CartridgeFileName, "memc" );
    LOG( "CardFileName = \"" + CardFileName );
    
    // step 3: form the full path
    return CardsFolder + PathSeparator + CardFileName;
}

// -----------------------------------------------------------------------------

// determine the path of the memory card corresponding to a given,
// game file, taking into account the emulator's card directory
// (this is only used when memory card handling is set to automatic)
string GetAutomaticSaveStatePath( const string& CartridgePath )
{
    // step 1: determine the emulator's card folder
    string SavestatesFolder = EmulatorFolder + "Savestates";
    
    // step 2: isolate file name and replace extension
    string CartridgeFileName = GetPathFileName( CartridgePath );
    
    // step 3: add current savestate slot and replace extension
    string FileNameWithoutExtension = GetFileWithoutExtension( CartridgeFileName );
    string SavestateFileName = FileNameWithoutExtension + "_Slot" + to_string( SavestatesSlot ) + ".state";
    
    // step 4: form the full path
    return SavestatesFolder + PathSeparator + SavestateFileName;
}


// =============================================================================
//      ENCAPSULATED GUI FUNCTIONS
// =============================================================================
// some of the GUI functions involve files and can potentially
// throw exceptions, so we have to add some logic to wrap them
// in try/catch blocks and report errors


void GUI_CreateMemoryCard( string MemoryCardPath )
{
    try
    {
        if( MemoryCardPath.empty() )
          MemoryCardPath = GetSaveFilePath( "Vircon32 cards (*.memc):memc" );
        
        if( !MemoryCardPath.empty() )
        {
            // ensure path has the proper extension
            if( GetFileExtension( MemoryCardPath ) != "memc" )
              MemoryCardPath += ".memc";
            
            // create the card
            Console.CreateMemoryCard( MemoryCardPath );
            
            // report only if we requested this manually
            if( Emulator.IsCardHandlingAuto() )
              return;
            
            DelayedMessageBox
            (
                SDL_MESSAGEBOX_INFORMATION,
                Texts( TextIDs::Dialogs_Done ),
                Texts( TextIDs::Dialogs_CardCreated_Label )
            );
        }
    }
    
    catch( const exception& e )
    {
        string Message = Texts( TextIDs::Errors_CreateCard_Label ) + string(e.what());
        DelayedMessageBox( SDL_MESSAGEBOX_ERROR, "Error", Message.c_str() );
    }
}

// -----------------------------------------------------------------------------

void GUI_UnloadMemoryCard()
{
    try
    {
        Console.UnloadMemoryCard();
    }
    
    catch( const exception& e )
    {
        string Message = Texts( TextIDs::Errors_UnloadCard_Label ) + string(e.what());
        DelayedMessageBox( SDL_MESSAGEBOX_ERROR, "Error", Message.c_str() );
    }
}

// -----------------------------------------------------------------------------

void GUI_LoadMemoryCard( string MemoryCardPath )
{
    try
    {
        if( MemoryCardPath.empty() )
          MemoryCardPath = GetLoadFilePath( "Vircon32 cards (*.memc):memc", LastMemoryCardDirectory );
        
        if( !MemoryCardPath.empty() )
        {
            LastMemoryCardDirectory = GetPathDirectory( MemoryCardPath );
            Console.LoadMemoryCard( MemoryCardPath );
            
            // update  list of recent cards
            AddRecentMemoryCardPath( MemoryCardPath );
        }
    }
    
    catch( const exception& e )
    {
        string Message = Texts( TextIDs::Errors_LoadCard_Label ) + string(e.what());
        DelayedMessageBox( SDL_MESSAGEBOX_ERROR, "Error", Message.c_str() );
    }
}

// -----------------------------------------------------------------------------

void GUI_ChangeMemoryCard( string MemoryCardPath )
{
    try
    {
        if( MemoryCardPath.empty() )
          MemoryCardPath = GetLoadFilePath( "Vircon32 cards (*.memc):memc", LastMemoryCardDirectory );
        
        if( !MemoryCardPath.empty() )
        {
            LastMemoryCardDirectory = GetPathDirectory( MemoryCardPath );
            Console.UnloadMemoryCard();
            Console.LoadMemoryCard( MemoryCardPath );
        }
    }
    
    catch( const exception& e )
    {
        string Message = Texts( TextIDs::Errors_ChangeCard_Label ) + string(e.what());
        DelayedMessageBox( SDL_MESSAGEBOX_ERROR, "Error", Message.c_str() );
    }
}

// -----------------------------------------------------------------------------

void GUI_AutoUpdateMemoryCard()
{
    try
    {
        // unload any previous card
        if( Console.HasMemoryCard() )
          Console.UnloadMemoryCard();
        
        // if there is no game, just remove any loaded card
        if( !Console.HasCartridge() )
          return;
        
        // determine the corresponding card file for current game game
        // otherwise load the corresponding card, if it exists
        string CartridePath = Console.GetCartridgeFileName();
        string MemoryCardPath = GetAutomaticMemoryCardPath( CartridePath );
        
        // ensure that the corresponding card file exists
        if( !FileExists( MemoryCardPath ) )
          GUI_CreateMemoryCard( MemoryCardPath );
        
        // load the card, but don't update latest cards list
        // (leave that for manually used cards)
        Console.LoadMemoryCard( MemoryCardPath );
    }
    
    catch( const exception& e )
    {
        string Message = Texts( TextIDs::Errors_AutoUpdateCard_Label ) + string(e.what());
        DelayedMessageBox( SDL_MESSAGEBOX_ERROR, "Error", Message.c_str() );
    }
}

// -----------------------------------------------------------------------------

void GUI_UnloadCartridge()
{
    try
    {
        Console.UnloadCartridge();
        
        // set window title
        SDL_SetWindowTitle( Video.GetWindow(), "Vircon32: No cartridge" );
        
        // automatic card handling
        if( Emulator.IsCardHandlingAuto() )
          GUI_AutoUpdateMemoryCard();
    }
    
    catch( const exception& e )
    {
        string Message = Texts( TextIDs::Errors_UnloadCartridge_Label ) + string(e.what());
        DelayedMessageBox( SDL_MESSAGEBOX_ERROR, "Error", Message.c_str() );
    }
}

// -----------------------------------------------------------------------------

void GUI_LoadCartridge( string CartridgePath )
{
    try
    {
        if( CartridgePath.empty() )
          CartridgePath = GetLoadFilePath( "Vircon32 roms (*.v32):v32", LastCartridgeDirectory );
        
        if( !CartridgePath.empty() )
        {
            LastCartridgeDirectory = GetPathDirectory( CartridgePath );
            
            Console.LoadCartridge( CartridgePath );
            Emulator.SetPower( true );
            
            // fix to prevent GUI from drawing
            // on the console's framebuffer
            MouseIsOnWindow = false;
            
            // set window title
            string WindowTitle = string("Vircon32: ") + Console.GetCartridgeTitle();
            SDL_SetWindowTitle( Video.GetWindow(), WindowTitle.c_str() );
            
            // update list of recent roms
            AddRecentCartridgePath( CartridgePath );
            
            // automatic card handling
            if( Emulator.IsCardHandlingAuto() )
              GUI_AutoUpdateMemoryCard();
        }
    }
    
    catch( const exception& e )
    {
        string Message = Texts( TextIDs::Errors_LoadCartridge_Label ) + string(e.what());
        DelayedMessageBox( SDL_MESSAGEBOX_ERROR, "Error", Message.c_str() );
    }
}

// -----------------------------------------------------------------------------

void GUI_ChangeCartridge( string CartridgePath )
{
    try
    {
        if( CartridgePath.empty() )
          CartridgePath = GetLoadFilePath( "Vircon32 roms (*.v32):v32", LastCartridgeDirectory );
        
        if( !CartridgePath.empty() )
        {
            LastCartridgeDirectory = GetPathDirectory( CartridgePath );
            
            Console.UnloadCartridge();
            Console.LoadCartridge( CartridgePath );
            Emulator.SetPower( true );
            
            // fix to prevent GUI from drawing
            // on the console's framebuffer
            MouseIsOnWindow = false;
            
            // set window title
            string WindowTitle = string("Vircon32: ") + Console.GetCartridgeTitle();
            SDL_SetWindowTitle( Video.GetWindow(), WindowTitle.c_str() );
            
            // update list of recent roms
            AddRecentCartridgePath( CartridgePath );
            
            // automatic card handling
            if( Emulator.IsCardHandlingAuto() )
              GUI_AutoUpdateMemoryCard();
        }
    }
    
    catch( const exception& e )
    {
        string Message = Texts( TextIDs::Errors_ChangeCartridge_Label ) + string(e.what());
        DelayedMessageBox( SDL_MESSAGEBOX_ERROR, "Error", Message.c_str() );
    }
}

// -----------------------------------------------------------------------------

// the BIOS files that are offered in the BIOS menu are the ones in this folder
string GetBiosFolder()
{
    return EmulatorFolder + "Bios" + PathSeparator;
}

// -----------------------------------------------------------------------------

// full path of the BIOS that is currently loaded; the startup BIOS
// is not loaded from the GUI, so its path is obtained from the settings
static string LoadedBiosPath;
static string LastBiosDirectory;

string GetLoadedBiosPath()
{
    if( LoadedBiosPath.empty() && Console.HasBios() )
      LoadedBiosPath = GetBiosFolder() + BiosFileName;
    
    return LoadedBiosPath;
}

// -----------------------------------------------------------------------------

// loads a BIOS, replacing the current one. Like for cartridges this
// is only allowed while the console is off (no live swapping)
void GUI_LoadBios( string BiosPath )
{
    if( Emulator.IsPowerOn() )
      return;
    
    try
    {
        if( BiosPath.empty() )
          BiosPath = GetLoadFilePath( "Vircon32 BIOS (*.v32):v32", LastBiosDirectory.empty()? GetBiosFolder() : LastBiosDirectory );
        
        if( !BiosPath.empty() )
        {
            LastBiosDirectory = GetPathDirectory( BiosPath );
            
            // remember what we had, in case the new one fails
            bool HadBios = Console.HasBios();
            string PreviousBiosPath = GetLoadedBiosPath();
            
            try
            {
                Console.LoadBios( BiosPath );
            }
            
            catch( const exception& )
            {
                // a failed load can leave the BIOS half loaded:
                // clean it up and go back to the previous one
                Console.UnloadBios();
                LoadedBiosPath = "";
                
                if( HadBios )
                {
                    try
                    {
                        Console.LoadBios( PreviousBiosPath );
                        LoadedBiosPath = PreviousBiosPath;
                    }
                    catch( const exception& ) { Console.UnloadBios(); }
                }
                
                throw;
            }
            
            LoadedBiosPath = BiosPath;
            
            // when the BIOS is in the BIOS folder, make it also
            // the startup BIOS (this is what the settings file saves)
            if( GetPathDirectory( BiosPath ) == GetBiosFolder() )
              BiosFileName = GetPathFileName( BiosPath );
        }
    }
    
    catch( const exception& e )
    {
        string Message = Texts( TextIDs::Errors_LoadBios_Label ) + string(e.what());
        DelayedMessageBox( SDL_MESSAGEBOX_ERROR, "Error", Message.c_str() );
    }
}

// -----------------------------------------------------------------------------

void GUI_SaveScreenshot( string FilePath )
{
    try
    {
        // if a path is not provided, an automatic
        // file name is created with time and date
        if( FilePath.empty() )
        {
            // obtain current time
            time_t CreationTime;
            time( &CreationTime );
            struct tm* CreationTimeInfo = localtime( &CreationTime );
            
            // determine a file name from current date and time
            // (Careful! C gives year counting from 1900)
            char FileName[ 40 ];
            
            snprintf
            (
                FileName,
                24,
                "%04hd-%02hhd-%02hhd %02hhd.%02hhd.%02hhd.png",
                CreationTimeInfo->tm_year+1900,
                CreationTimeInfo->tm_mon+1,
                CreationTimeInfo->tm_mday,
                CreationTimeInfo->tm_hour,
                CreationTimeInfo->tm_min,
                CreationTimeInfo->tm_sec
            );
            
            // place the screenshot in the screenshots subfolder
            FilePath = EmulatorFolder + "Screenshots" + PathSeparator + FileName;
        }
        
        // now just call the screenshot save function
        SaveScreenshot( FilePath );
        
        // report success
        DelayedMessageBox
        (
            SDL_MESSAGEBOX_INFORMATION,
            Texts( TextIDs::Dialogs_Done ),
            Texts( TextIDs::Dialogs_ScreenshotSaved_Label )
        );
    }
    
    catch( exception& e )
    {
        string MessageBoxText = Texts( TextIDs::Errors_SaveScreenshot_Label ) + string(e.what());
        DelayedMessageBox( SDL_MESSAGEBOX_ERROR, "Error", MessageBoxText.c_str() );
    }
}

// -----------------------------------------------------------------------------

void GUI_LoadState()
{
    try
    {
        string SavestatePath = GetAutomaticSaveStatePath( Console.GetCartridgeFileName() );
        LoadState( SavestatePath );
    }
    catch( exception& e )
    {
        string MessageBoxText = Texts( TextIDs::Errors_LoadState_Label ) + string(e.what());
        DelayedMessageBox( SDL_MESSAGEBOX_ERROR, "Error", MessageBoxText.c_str() );
    }
}

// -----------------------------------------------------------------------------

void GUI_SaveState()
{
    try
    {
        string SavestatePath = GetAutomaticSaveStatePath( Console.GetCartridgeFileName() );
        SaveState( SavestatePath );
    }
    catch( exception& e )
    {
        string MessageBoxText = Texts( TextIDs::Errors_SaveState_Label ) + string(e.what());
        DelayedMessageBox( SDL_MESSAGEBOX_ERROR, "Error", MessageBoxText.c_str() );
    }
}


// =============================================================================
//      SUPPORT FOR DELAYED FILE GUI ACTIONS
// =============================================================================
// Under Linux there is a risk that performing I/O
// actions related to emulator resource files will
// crash the emulator if they are performed during
// GUI processing. To prevent that, we will instead
// store the requested action to perform it after
// GUI processing has finished for the current frame

enum class DelayedFileActions
{
    None,
    DevChannelOpenStorage,
    DevChannelNewStorage,
    UnloadCartridge,
    LoadCartridge,
    ChangeCartridge,
    CreateMemoryCard,
    UnloadMemoryCard,
    LoadMemoryCard,
    ChangeMemoryCard,
    LoadBios
};

DelayedFileActions PendingAction = DelayedFileActions::None;
string PendingActionPath = "";
int PendingDevChannel = 0;


// =============================================================================
//      V32DEV SERVER: FILES AND ERRORS
// =============================================================================
// The v32dev server built into the console (see ConsoleLogic/V32DevServer.hpp)
// serves the 4 channels of the memory card mailbox. These are the actions that
// its menu (in the Memory card menu) needs

// options for the next storage file picked (they are part of what a channel serves)
static bool DevStorageBytesMode = false;
static bool DevStorageReadOnly = false;
static string LastDevStorageDirectory;

// size of the images created by the menu: 8 MiB, as 16384 sectors of 512 bytes
static const int DevNewImageSectors = 16384;

// the port of a channel's serial:tcp (in the settings file it can be any)
static int DevTcpPort( int Channel )
{
    return 3200 + Channel;
}

static void DevServerError( const string& Message )
{
    DelayedMessageBox( SDL_MESSAGEBOX_ERROR, "v32dev", Message.c_str() );
}

static void GUI_SetDevChannel( int Channel, const string& Spec )
{
    string Error;

    if( !Console.SetDevServerChannel( Channel, Spec, Error ) )
      DevServerError( "Channel " + to_string( Channel ) + ": " + Error );
}

// asks for a file (no file type filter) and makes the channel serve it as storage
static void GUI_DevChannelStorage( int Channel, bool CreateNew )
{
    if( LastDevStorageDirectory.empty() )
      LastDevStorageDirectory = EmulatorFolder;

    string Path = (CreateNew? GetSaveFilePath( nullptr, LastDevStorageDirectory ) : GetLoadFilePath( nullptr, LastDevStorageDirectory ));

    if( Path.empty() )
      return;

    LastDevStorageDirectory = GetPathDirectory( Path );

    // (an existing file is used as it is: it is only created when it is not there)
    string Spec = "storage:" + Path;

    if( DevStorageBytesMode )
      Spec += ",bytes";

    if( DevStorageReadOnly && !CreateNew )
      Spec += ",ro";

    if( CreateNew )
      Spec += ",create=" + to_string( DevNewImageSectors );

    GUI_SetDevChannel( Channel, Spec );
}


// =============================================================================
//      INDIVIDUAL MENUS IN THE MENU BAR
// =============================================================================


void ProcessMenuConsole()
{
    if( !ImGui::BeginMenu( Texts(TextIDs::Menus_Console) ) )
      return;
    
    if( Emulator.IsPowerOn() )
    {
        if( ImGui::MenuItem( Texts(TextIDs::Console_PowerOff) ) )
          Emulator.SetPower( false );
          
        if( ImGui::MenuItem( Texts(TextIDs::Console_Reset) ) )
        {
            Emulator.Reset();
            ShowEmulatorWindow();
        }
    }
    else
    {
        if( ImGui::MenuItem( Texts(TextIDs::Console_PowerOn) ) )
        {
            Emulator.SetPower( true );
            MouseIsOnWindow = false;
        }
    }
    
    ImGui::Separator();
    
    // allow savestates only during a game
    bool EnableSavestates = (Emulator.IsPowerOn() && Console.HasCartridge());
    
    if( ImGui::MenuItem( Texts(TextIDs::Console_SaveState), nullptr, false, EnableSavestates ) )
      GUI_SaveState();
    
    if( ImGui::MenuItem( Texts(TextIDs::Console_LoadState), nullptr, false, EnableSavestates ) )
      GUI_LoadState();
    
    // but choosing slot is allowed at any moment
    if( ImGui::BeginMenu( Texts(TextIDs::Console_StateSlot) ) )
    {
        for( int Slot = 1; Slot <=4; Slot++ )
        {
            const char* ItemText = (Texts(TextIDs::Console_Slot) + to_string( Slot )).c_str();
            
            if( ImGui::MenuItem( ItemText, nullptr, (SavestatesSlot == Slot), true ) )
              SavestatesSlot = Slot;
        }
        
        ImGui::EndMenu();
    }

    ImGui::Separator();
    
    if( ImGui::MenuItem( Texts(TextIDs::Console_Quit) ) )
      GlobalLoopActive = false;
    
    ImGui::EndMenu();
}

// -----------------------------------------------------------------------------

void ProcessMenuCartridge()
{
    if( !ImGui::BeginMenu( Texts(TextIDs::Menus_Cartridge) ) )
      return;
    
    // first, display the current cartridge
    if( !Console.HasCartridge() )
    {
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
        ImGui::Text( "%s", Texts(TextIDs::Cartridge_NoCartridge) );
        ImGui::PopStyleVar();
        ImGui::Separator();
    }
    else
    {
        string DisplayedName = "[ " + Console.GetCartridgeFileName() + " ]";
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
        ImGui::Text( "%s", DisplayedName.c_str() );
        ImGui::PopStyleVar();
        ImGui::Separator();
    }
    
    // now display the actual options
    if( !Emulator.IsPowerOn() )
    {
        if( !Console.HasCartridge() )
        {
            if( ImGui::MenuItem( Texts(TextIDs::Cartridge_Load) ) )
              PendingAction = DelayedFileActions::LoadCartridge;
        }
        
        else
        {
            if( ImGui::MenuItem( Texts(TextIDs::Cartridge_Change) ) )
              PendingAction = DelayedFileActions::ChangeCartridge;
            
            if( ImGui::MenuItem( Texts(TextIDs::Cartridge_Unload) ) )
              PendingAction = DelayedFileActions::UnloadCartridge;
        }
    }
    
    else
    {
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
        ImGui::Text( "%s", Texts(TextIDs::Cartridge_Locked) );
        ImGui::PopStyleVar();
    }
    
    if( !Emulator.IsPowerOn() )
    {
        // show title for recent files list
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
        {
            ImGui::Separator();
            ImGui::Text( "%s", Texts(TextIDs::Cartridge_RecentTitle) );
        
            if( RecentCartridgePaths.empty() )
              ImGui::Text( "%s", Texts(TextIDs::Cartridge_RecentEmpty) );
        }
        ImGui::PopStyleVar();
        
        // show the list of last files
        int OrderNumber = 1;
        
        for( string& CartridgePath: RecentCartridgePaths )
        {
            string FileName = GetPathFileName( CartridgePath );
            FileName = to_string( OrderNumber++ ) + ") " + FileName;
            
            if( ImGui::MenuItem( FileName.c_str() ) )
            {
                PendingAction = DelayedFileActions::ChangeCartridge;
                PendingActionPath = CartridgePath;
            }
        }
        
        // add the option to clear the list
        if( !RecentCartridgePaths.empty() )
          if( ImGui::MenuItem( Texts(TextIDs::Cartridge_RecentClear) ) )
            RecentCartridgePaths.clear();
    }
    
    ImGui::EndMenu();
}

// -----------------------------------------------------------------------------

// short text for what a channel serves, to label its menu
static string DevChannelSummary( int Channel )
{
    DEV::ChannelInfo Info = Console.DevServer.GetChannelInfo( Channel );

    if( !Info.Error.empty() )
      return "error";

    DEV::DeviceSpec Spec;
    string Error;

    if( Info.Spec.empty() || !DEV::DeviceSpec::Parse( Info.Spec, Spec, Error ) )
      return "off";

    switch( Spec.Kind )
    {
        case DEV::DeviceSpec::Storage:      return "storage " + GetPathFileName( Spec.Path );
        case DEV::DeviceSpec::SerialEcho:   return "serial echo";
        case DEV::DeviceSpec::SerialStdio:  return "serial console";
        case DEV::DeviceSpec::SerialTcp:    return "serial tcp " + to_string( Spec.Port );
        default:                            return "off";
    }
}

// dimmed text in a menu
static void DevMenuNote( const string& Text )
{
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
    ImGui::Text( "%s", Text.c_str() );
    ImGui::PopStyleVar();
}

// v32dev server: lets a program use files and a terminal of this computer through
// the memory card, with no host program (see docs/v32dev/PROTOCOL.md)
static void ProcessMenuDevServer()
{
    if( !ImGui::BeginMenu( "v32dev server" ) )
      return;

    bool Enabled = Console.IsDevServerEnabled();

    if( ImGui::MenuItem( "Enabled", nullptr, Enabled, true ) )
      Console.SetDevServerEnabled( !Enabled );

    DevMenuNote( "Status: " + Console.GetDevServerStatus() );

    if( Console.DevServer.IsControlledByEnvironment() )
      DevMenuNote( "(set by V32DEV_SERVER; not saved)" );

    ImGui::Separator();

    for( int Channel = 0; Channel < DEV::Channels; Channel++ )
    {
        // (the part after ### is the menu's identity, so the label can change)
        string Label = "Channel " + to_string( Channel ) + ": " + DevChannelSummary( Channel ) + "###v32devch" + to_string( Channel );

        if( !ImGui::BeginMenu( Label.c_str() ) )
          continue;

        DEV::ChannelInfo Info = Console.DevServer.GetChannelInfo( Channel );

        if( !Info.Error.empty() )
            DevMenuNote( "Error: " + Info.Error );

        else if( Info.Serving )
        {
            DevMenuNote( Info.Description );
            DevMenuNote( string( Info.ProgramOpen? "program connected: " : "program not connected: " )
                       + to_string( (unsigned long long)Info.WordsFromProgram ) + " words in, "
                       + to_string( (unsigned long long)Info.WordsToProgram ) + " words out" );
        }

        else if( !Info.Spec.empty() )
            DevMenuNote( "Will serve: " + Info.Spec );

        ImGui::Separator();

        if( ImGui::MenuItem( "Off", nullptr, Info.Spec.empty(), true ) )
          GUI_SetDevChannel( Channel, "" );

        ImGui::Separator();

        if( ImGui::MenuItem( "Storage: open file..." ) )
        {
            PendingAction = DelayedFileActions::DevChannelOpenStorage;
            PendingDevChannel = Channel;
        }

        if( ImGui::MenuItem( "Storage: new image..." ) )
        {
            PendingAction = DelayedFileActions::DevChannelNewStorage;
            PendingDevChannel = Channel;
        }

        ImGui::MenuItem( "Byte mode (next file)", nullptr, &DevStorageBytesMode );
        ImGui::MenuItem( "Read only (next file)", nullptr, &DevStorageReadOnly );

        ImGui::Separator();

        if( ImGui::MenuItem( "Serial: echo", nullptr, Info.Spec == "serial:echo", true ) )
          GUI_SetDevChannel( Channel, "serial:echo" );

        if( ImGui::MenuItem( "Serial: console (stdin/stdout)", nullptr, Info.Spec == "serial:stdio", true ) )
          GUI_SetDevChannel( Channel, "serial:stdio" );

        string TcpSpec = "serial:tcp=" + to_string( DevTcpPort( Channel ) );
        string TcpLabel = "Serial: TCP 127.0.0.1:" + to_string( DevTcpPort( Channel ) );

        if( ImGui::MenuItem( TcpLabel.c_str(), nullptr, Info.Spec == TcpSpec, true ) )
          GUI_SetDevChannel( Channel, TcpSpec );

        ImGui::EndMenu();
    }

    ImGui::EndMenu();
}

// -----------------------------------------------------------------------------

void ProcessMenuMemoryCard()
{
    if( !ImGui::BeginMenu( Texts(TextIDs::Menus_Card) ) )
      return;
    
    // first, display the current cartridge
    if( !Console.HasMemoryCard() )
    {
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
        ImGui::Text( "%s", Texts(TextIDs::Card_NoCard) );
        ImGui::PopStyleVar();
        ImGui::Separator();
    }
    else
    {
        string DisplayedName = "[ " + Console.GetMemoryCardFileName() + " ]";
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
        ImGui::Text( "%s", DisplayedName.c_str() );
        ImGui::PopStyleVar();
        ImGui::Separator();
    }
    
    // hide actual options when memory card handling is set to automatic
    if( Emulator.IsCardHandlingAuto() )
    {
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
        ImGui::Text( "%s", Texts(TextIDs::Options_CardsAuto) );
        ImGui::PopStyleVar();

        // (the server works the same with cards that are handled automatically)
        ImGui::Separator();
        ProcessMenuDevServer();

        ImGui::EndMenu();
        return;
    }
    
    // now display the actual options
    if( ImGui::MenuItem( Texts(TextIDs::Card_Create) ) )
      PendingAction = DelayedFileActions::CreateMemoryCard;
    
    if( !Console.HasMemoryCard() )
    {
        if( ImGui::MenuItem( Texts(TextIDs::Card_Load) ) )
          PendingAction = DelayedFileActions::LoadMemoryCard;
    }
    
    else
    {
        if( ImGui::MenuItem( Texts(TextIDs::Card_Change) ) )
          PendingAction = DelayedFileActions::ChangeMemoryCard;
        
        if( ImGui::MenuItem( Texts(TextIDs::Card_Unload) ) )
          PendingAction = DelayedFileActions::UnloadMemoryCard;
    }
    
    // show title for recent files list
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
    {
        ImGui::Separator();
        ImGui::Text( "%s", Texts(TextIDs::Card_RecentTitle) );
    
        if( RecentCartridgePaths.empty() )
          ImGui::Text( "%s", Texts(TextIDs::Card_RecentEmpty) );
    }
    ImGui::PopStyleVar();
    
    // show the list of last files
    int OrderNumber = 1;
    
    for( string& MemoryCardPath: RecentMemoryCardPaths )
    {
        string FileName = GetPathFileName( MemoryCardPath );
        FileName = to_string( OrderNumber++ ) + ") " + FileName;
        
        if( ImGui::MenuItem( FileName.c_str() ) )
        {
            PendingAction = DelayedFileActions::ChangeMemoryCard;
            PendingActionPath = MemoryCardPath;
        }
    }
    
    // add the option to clear the list
    if( !RecentMemoryCardPaths.empty() )
      if( ImGui::MenuItem( Texts(TextIDs::Card_RecentClear) ) )
        RecentMemoryCardPaths.clear();
    
    ImGui::Separator();
    ProcessMenuDevServer();
    
    ImGui::EndMenu();
}

// -----------------------------------------------------------------------------

void ProcessMenuBios()
{
    if( !ImGui::BeginMenu( Texts(TextIDs::Menus_Bios) ) )
      return;
    
    // first, display the current BIOS
    if( !Console.HasBios() )
    {
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
        ImGui::Text( "%s", Texts(TextIDs::Bios_NoBios) );
        ImGui::PopStyleVar();
        ImGui::Separator();
    }
    else
    {
        string DisplayedName = "[ " + Console.BiosFileName + " ]";
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
        ImGui::Text( "%s", DisplayedName.c_str() );
        ImGui::PopStyleVar();
        ImGui::Separator();
    }
    
    // no live swapping: the BIOS can only be changed while the console is off
    if( Emulator.IsPowerOn() )
    {
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
        ImGui::Text( "%s", Texts(TextIDs::Bios_Locked) );
        ImGui::PopStyleVar();
        ImGui::EndMenu();
        return;
    }
    
    // choose any BIOS file (when there is none this is "Load")
    if( !Console.HasBios() )
    {
        if( ImGui::MenuItem( Texts(TextIDs::Bios_Load) ) )
          PendingAction = DelayedFileActions::LoadBios;
    }
    else
    {
        if( ImGui::MenuItem( Texts(TextIDs::Bios_Change) ) )
          PendingAction = DelayedFileActions::LoadBios;
    }
    
    // find the files in the BIOS folder; the standard BIOS
    // is always the first one, when it is available
    string BiosFolder = GetBiosFolder();
    string StandardBios = "StandardBios.v32";
    vector< string > BiosFiles = ListFilesWithExtension( BiosFolder, "v32" );
    
    bool StandardBiosFound = false;
    
    for( auto Position = BiosFiles.begin(); Position != BiosFiles.end(); Position++ )
    {
        string Lowercase = *Position;
        
        for( char& Character: Lowercase )
          Character = tolower( (unsigned char)Character );
        
        if( Lowercase == "standardbios.v32" )
        {
            StandardBios = *Position;
            BiosFiles.erase( Position );
            StandardBiosFound = true;
            break;
        }
    }
    
    if( StandardBiosFound || FileExists( BiosFolder + StandardBios ) )
      BiosFiles.insert( BiosFiles.begin(), StandardBios );
    
    // show title for the list of files
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
    {
        ImGui::Separator();
        ImGui::Text( "%s", Texts(TextIDs::Bios_ListTitle) );
        
        if( BiosFiles.empty() )
          ImGui::Text( "%s", Texts(TextIDs::Bios_ListEmpty) );
    }
    ImGui::PopStyleVar();
    
    // show the list of files, marking the current one
    string CurrentBiosPath = GetLoadedBiosPath();
    
    for( string& BiosFile: BiosFiles )
    {
        string BiosPath = BiosFolder + BiosFile;
        bool IsCurrent = Console.HasBios() && (BiosPath == CurrentBiosPath);
        
        if( ImGui::MenuItem( BiosFile.c_str(), nullptr, IsCurrent, true ) && !IsCurrent )
        {
            PendingAction = DelayedFileActions::LoadBios;
            PendingActionPath = BiosPath;
        }
    }
    
    ImGui::EndMenu();
}

// -----------------------------------------------------------------------------

void ProcessMenuGamepads()
{
    if( !ImGui::BeginMenu( Texts(TextIDs::Menus_Gamepads) ) )
      return;
    
    // check if the keyboard is free: it can be used by a single gamepad,
    // and only as one of its 2 device types (keyboard or v32kbd)
    bool KeyboardIsUsed = (Gamepads.GetKeyboardGamepad() >= 0);
    bool V32KbdIsUsed   = (Gamepads.GetV32KbdGamepad()   >= 0);
    
    // the mouse can also be used by a single gamepad, as v32mouse
    bool V32MouseIsUsed = (Gamepads.GetV32MouseGamepad() >= 0);
    
    // show devices for the 4 gamepads
    for( int Gamepad = 0; Gamepad < 4; Gamepad++ )
    {
        string MenuText = Texts(TextIDs::Gamepads_Gamepad) + string(" ") + to_string( Gamepad+1 );
        bool OptionSelected;
        
        if( ImGui::BeginMenu( MenuText.c_str() ) )
        {
            OptionSelected = (Gamepads.MappedGamepads[ Gamepad ].Type == DeviceTypes::NoDevice);
            
            if( ImGui::MenuItem( Texts(TextIDs::Gamepads_NoDevice), nullptr, OptionSelected, true ) )
            {
                Gamepads.MappedGamepads[ Gamepad ].Type = DeviceTypes::NoDevice;
                Gamepads.AssignAllInputDevices();
            }
            
            OptionSelected = (Gamepads.MappedGamepads[ Gamepad ].Type == DeviceTypes::Keyboard);
            
            bool DisableKeyboard = (KeyboardIsUsed || V32KbdIsUsed) && !OptionSelected;
            
            if( DisableKeyboard )
              ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
            
            // check if the keyboard is free
            if( ImGui::MenuItem( Texts(TextIDs::Gamepads_Keyboard), nullptr, OptionSelected, !DisableKeyboard ) )
            {
                Gamepads.MappedGamepads[ Gamepad ].Type = DeviceTypes::Keyboard;
                Gamepads.AssignAllInputDevices();
            }
            
            if( DisableKeyboard )
              ImGui::PopStyleVar();
            
            // v32kbd follows the same rules as the keyboard
            OptionSelected = (Gamepads.MappedGamepads[ Gamepad ].Type == DeviceTypes::V32Kbd);
            
            bool DisableV32Kbd = (KeyboardIsUsed || V32KbdIsUsed) && !OptionSelected;
            
            if( DisableV32Kbd )
              ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
            
            if( ImGui::MenuItem( V32KBD_PROFILE_NAME, nullptr, OptionSelected, !DisableV32Kbd ) )
            {
                Gamepads.MappedGamepads[ Gamepad ].Type = DeviceTypes::V32Kbd;
                Gamepads.AssignAllInputDevices();
            }
            
            if( DisableV32Kbd )
              ImGui::PopStyleVar();
            
            // v32mouse can only be used by 1 gamepad
            OptionSelected = (Gamepads.MappedGamepads[ Gamepad ].Type == DeviceTypes::V32Mouse);
            
            bool DisableV32Mouse = V32MouseIsUsed && !OptionSelected;
            
            if( DisableV32Mouse )
              ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
            
            if( ImGui::MenuItem( V32MOUSE_PROFILE_NAME, nullptr, OptionSelected, !DisableV32Mouse ) )
            {
                Gamepads.MappedGamepads[ Gamepad ].Type = DeviceTypes::V32Mouse;
                Gamepads.AssignAllInputDevices();
            }
            
            if( DisableV32Mouse )
              ImGui::PopStyleVar();
            
            // show every available profile
            auto JoystickProfiles = Gamepads.ReadAllJoystickProfiles();
            
            for( auto Pair = JoystickProfiles.begin(); Pair != JoystickProfiles.end(); Pair++ )
            {
                JoystickMapping* JoystickProfile = Pair->second;
                OptionSelected = (Gamepads.MappedGamepads[ Gamepad ].Type == DeviceTypes::Joystick)
                              && (Gamepads.MappedGamepads[ Gamepad ].GUID == JoystickProfile->GUID);
                
                if( ImGui::MenuItem( JoystickProfile->ProfileName.c_str(), nullptr, OptionSelected, true ) )
                {
                    Gamepads.MappedGamepads[ Gamepad ].Type = DeviceTypes::Joystick;
                    Gamepads.MappedGamepads[ Gamepad ].GUID = JoystickProfile->GUID;
                    Gamepads.AssignAllInputDevices();
                }
            }
            
            ImGui::EndMenu();
        }
    }
    
    // v32mouse sensitivity: host mouse motion per counter step
    // (only shown when the device is in use)
    if( V32MouseIsUsed )
    {
        ImGui::Separator();
        
        if( ImGui::BeginMenu( V32MOUSE_PROFILE_NAME " speed" ) )
        {
            const int Options[] = { 1, 2, 3, 4, 6, 8 };
            
            for( int CountsPerStep: Options )
            {
                string OptionText = to_string( CountsPerStep ) + (CountsPerStep == 1? " count" : " counts") + " per step";
                
                if( CountsPerStep == V32Mouse::DefaultCountsPerStep )
                  OptionText += " (default)";
                
                bool OptionSelected = (Gamepads.V32MouseCountsPerStep == CountsPerStep);
                
                if( ImGui::MenuItem( OptionText.c_str(), nullptr, OptionSelected, true ) )
                  Gamepads.V32MouseCountsPerStep = CountsPerStep;
            }
            
            ImGui::EndMenu();
        }
        
        #if defined(__APPLE__)
          ImGui::TextDisabled( "Click game to capture mouse, left Control+Option releases" );
        #else
          ImGui::TextDisabled( "Click game to capture mouse, left Ctrl+Alt releases" );
        #endif
    }
    
    ImGui::EndMenu();
}

// -----------------------------------------------------------------------------

void ProcessMenuOptions()
{
    if( !ImGui::BeginMenu( Texts(TextIDs::Menus_Options) ) )
      return;
    
    if( ImGui::BeginMenu( Texts(TextIDs::Options_VideoSize) ) )
    {
        if( ImGui::MenuItem( "x1  (Ctrl+1)" ) )
          SetWindowZoom( 1 );
          
        if( ImGui::MenuItem( "x2  (Ctrl+2)" ) )
          SetWindowZoom( 2 );
        
        if( ImGui::MenuItem( "x3  (Ctrl+3)" ) )
          SetWindowZoom( 3 );
        
        if( ImGui::MenuItem( Texts(TextIDs::Options_FullScreen) ) )
          SetFullScreen();
        
        ImGui::EndMenu();
    }
    
    if( ImGui::BeginMenu( Texts(TextIDs::Options_SoundVolume) ) )
    {
        // process volume slider
        int Volume = 100 * Audio.GetOutputVolume();
        ImGui::SetNextItemWidth( 80 * Video.GetRelativeWindowWidth() );
        
        if( ImGui::SliderInt( "##Volume", &Volume, 0, 100 ) )
          Audio.SetOutputVolume( Volume / 100.0 );
        
        // process mute checkbox
        bool Mute = Audio.IsMuted();
        
        if( ImGui::Checkbox( Texts(TextIDs::Options_Mute), &Mute ) )
          Audio.SetMute( Mute );
        
        ImGui::EndMenu();
    }
    
    if( ImGui::BeginMenu( Texts(TextIDs::Options_Language) ) )
    {
        if( ImGui::MenuItem( Texts(TextIDs::Options_English), nullptr, (CurrentLanguage == &LanguageEnglish[0]), true ) )
          SetLanguage( "English" );
          
        if( ImGui::MenuItem( Texts(TextIDs::Options_Spanish), nullptr, (CurrentLanguage == &LanguageSpanish[0]), true ) )
          SetLanguage( "Spanish" );
        
        ImGui::EndMenu();
    }
    
    if( ImGui::BeginMenu( Texts(TextIDs::Options_MemoryCards) ) )
    {
        if( ImGui::MenuItem( Texts(TextIDs::Options_CardsAuto), nullptr, Emulator.IsCardHandlingAuto(), true ) )
        {
            Emulator.SetCardHandling( true );
            GUI_AutoUpdateMemoryCard();
        }
          
        if( ImGui::MenuItem( Texts(TextIDs::Options_CardsManual), nullptr, !Emulator.IsCardHandlingAuto(), true ) )
          Emulator.SetCardHandling( false );
        
        ImGui::EndMenu();
    }
    
    // allow to take a screenshot only when console is turned on
    if( ImGui::MenuItem( Texts(TextIDs::Options_Screenshot), nullptr, false, Emulator.IsPowerOn() ) )
      GUI_SaveScreenshot();
    
    ImGui::EndMenu();
}

// -----------------------------------------------------------------------------

void ProcessMenuHelp()
{
    if( !ImGui::BeginMenu( Texts(TextIDs::Menus_Help) ) )
      return;
    
    if( ImGui::MenuItem( Texts(TextIDs::Help_QuickGuide) ) )
    {
        DelayedMessageBox
        (
            SDL_MESSAGEBOX_INFORMATION,
            Texts( TextIDs::Dialogs_Guide_Title ),
            Texts( TextIDs::Dialogs_Guide_Label )
        );
    }
    
    if( ImGui::MenuItem( Texts(TextIDs::Help_ShowReadme) ) )
    {
        // unfortunately the way to open a text file is
        // dependent on the underlying operating system
        #if defined(__linux__) || defined(__FreeBSD__) || defined(__NetBSD__) || defined(__OpenBSD__) || defined(__DragonFly__)
          string ReadmeCommand = "xdg-open \"" + EmulatorFolder + Texts(TextIDs::FileNames_Readme) + "\"";
          system( ReadmeCommand.c_str() );
          
        #elif defined(WINDOWS_OS)
          string ReadmeCommand = "start notepad \"" + EmulatorFolder + Texts(TextIDs::FileNames_Readme) + "\"";
          wstring ReadmeCommandUTF16 = ToUTF16( ReadmeCommand );
          _wsystem( ReadmeCommandUTF16.c_str() );
        
        #elif defined(__APPLE__)
          string ReadmeCommand = "open -a TextEdit \"" + EmulatorFolder + Texts(TextIDs::FileNames_Readme) + "\"";
          system( ReadmeCommand.c_str() );
          
        #else
          #error No information on how to show Readme file in this operating system!

        #endif
    }
    
    if( ImGui::MenuItem( Texts(TextIDs::Help_About) ) )
    {
        DelayedMessageBox
        (
            SDL_MESSAGEBOX_INFORMATION,
            Texts( TextIDs::Dialogs_About_Title ),
            Texts( TextIDs::Dialogs_About_Label )
        );
    }
    
    ImGui::EndMenu();
}

// -----------------------------------------------------------------------------

void ProcessLabelCPU()
{
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
    
    // loads are not applicable if the machine is off
    if( !Emulator.IsPowerOn() )
      ImGui::Text( "%s", Texts(TextIDs::Status_ConsoleOff) );
    
    // not applicable either if the machine is halted
    else if( Console.IsCPUHalted() )
      ImGui::Text( "%s", Texts(TextIDs::Status_CPUHalted) );
    
    // show the maximum load of the last 2 frames
    else
    {
        int CPULoad = Console.GetCPULoad();
        int GPULoad = Console.GetGPULoad();
        ImGui::Text( "CPU %d%%, GPU %d%%", CPULoad, GPULoad );
    }
    
    ImGui::PopStyleVar();
}


// =============================================================================
//      GENERAL GUI RELATED FUNCTIONS
// =============================================================================


// since GUI overlaps the emulator output, we need some
// sensible policy to decide when it is actually needed
bool GUIMustBeDrawn()
{
    // while v32mouse has the mouse captured the GUI can't be used
    if( Gamepads.IsV32MouseCaptured() )
      return false;
    
    if( Video.IsFullScreen() )
      return ImGui::GetIO().WantCaptureMouse;
    
    return MouseIsOnWindow;
}

// -----------------------------------------------------------------------------

// renders the emulator's framebuffer onto the main program's
// window to make it visible. Since the console implementation
// can change OpenGL's render properties, we need to wrap this
// to ensure the framebuffer is rendered correctly
void ShowEmulatorWindow()
{
    glEnable( GL_BLEND );
    
    // to do the actual drawing on the screen
    // correctly we have to temporarily 
    // override render settings in OpenGL
    GPUColor PreviousMultiplyColor = Video.GetMultiplyColor();
    IOPortValues PreviousBlendingMode = Video.GetBlendingMode();
    Video.SetMultiplyColor( GPUColor{ 255, 255, 255, 255 } );
    Video.SetBlendingMode( IOPortValues::GPUBlendingMode_Alpha );
    
    // if the emulator is on, draw its display
    // on our window; otherwise just show a "no
    // signal" indicator on a black screen
    Video.RenderToScreen();
    
    if( Emulator.IsPowerOn() )
      Video.DrawFramebufferOnScreen();
    else
      NoSignalTexture.Draw( 0, 0, Constants::ScreenWidth, Constants::ScreenHeight );
    
    // if GUI is showing, darken the screen
    if( GUIMustBeDrawn() )
      Video.ClearScreen( GPUColor{ 0, 16, 32, 210 } );
    
    // now restore the console's render parameters
    Video.SetMultiplyColor( PreviousMultiplyColor );
    Video.SetBlendingMode( PreviousBlendingMode );
}

// -----------------------------------------------------------------------------

// handles all calls to ImGui to manage and render all of our
// GUI elements onto the main program's window. Since the console
// implementation can change OpenGL's render properties, we need
// to wrap this to ensure the framebuffer is rendered correctly
void RenderGUI()
{
    // delete any previous pending actions
    PendingAction = DelayedFileActions::None;
    PendingActionPath = "";
    
    // remove any emulator blending modes
    IOPortValues PreviousBlendingMode = Video.GetBlendingMode();
    Video.SetBlendingMode( IOPortValues::GPUBlendingMode_Alpha );
    
    // start new frame in imgui
    ImGui_ImplOpenGL3_NewFrame();
    
    // while v32mouse has the mouse captured, the SDL backend is
    // skipped: it would read the mouse (so clicks on the game could
    // operate the invisible GUI), and also show the host pointer and
    // capture the mouse on its own, interfering with relative mode
    if( Gamepads.IsV32MouseCaptured() )
    {
        ImGuiIO& io = ImGui::GetIO();
        io.MousePos = ImVec2( -FLT_MAX, -FLT_MAX );
        
        for( bool& ButtonDown: io.MouseDown )
          ButtonDown = false;
    }
    
    else ImGui_ImplSDL2_NewFrame( Video.GetWindow() );
    
    ImGui::NewFrame();
    
    // show the main menu bar
    if( ImGui::BeginMainMenuBar() )
    {
        // menus
        ProcessMenuConsole();
        ProcessMenuCartridge();
        ProcessMenuMemoryCard();
        ProcessMenuBios();
        ProcessMenuGamepads();
        ProcessMenuOptions();
        ProcessMenuHelp();
        
        // CPU% label
        ProcessLabelCPU();
        
        ImGui::EndMainMenuBar();
    }
    
    // (2) Render imgui
    if( GUIMustBeDrawn() )
    {
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData( ImGui::GetDrawData() );
    }
    else ImGui::EndFrame();
    
    // pause the emulator when GUI is used
    if( GUIMustBeDrawn() )
      Emulator.Pause();
    
    else if( Emulator.IsPaused() )
      Emulator.Resume();
    
    // now restore the console's render parameters
    Video.SetBlendingMode( PreviousBlendingMode );
    
    // only after GUI processing is done, we can
    // safely perform any file processing actions
    // that were requested from menu options
    switch( PendingAction )
    {
        // cartridge file actions
        case DelayedFileActions::UnloadCartridge:
            GUI_UnloadCartridge();
            break;
        case DelayedFileActions::LoadCartridge:
            GUI_LoadCartridge( PendingActionPath );
            break;
        case DelayedFileActions::ChangeCartridge:
            GUI_ChangeCartridge( PendingActionPath );
            break;
            
        // v32dev server channel files
        case DelayedFileActions::DevChannelOpenStorage:
            GUI_DevChannelStorage( PendingDevChannel, false );
            break;
        case DelayedFileActions::DevChannelNewStorage:
            GUI_DevChannelStorage( PendingDevChannel, true );
            break;
        
        // memory card file actions
        case DelayedFileActions::CreateMemoryCard:
            GUI_CreateMemoryCard();
            break;
        case DelayedFileActions::UnloadMemoryCard:
            GUI_UnloadMemoryCard();
            break;
        case DelayedFileActions::LoadMemoryCard:
            GUI_LoadMemoryCard( PendingActionPath );
            break;
        case DelayedFileActions::ChangeMemoryCard:
            GUI_ChangeMemoryCard( PendingActionPath );
            break;
        
        // BIOS file actions
        case DelayedFileActions::LoadBios:
            GUI_LoadBios( PendingActionPath );
            break;
        
        // in other cases no actions are performed
        case DelayedFileActions::None: break;
        default: break;
    }
}
