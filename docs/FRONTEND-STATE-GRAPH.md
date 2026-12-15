---
title: "Frontend state and transition graph"
summary: "UML state maps and route inventory for observed English frontend flows, with unresolved branches kept visible."
category: tracking
status: in-progress
tags:
  - frontend
  - state-machine
  - evidence
---

# Frontend state and transition graph

These UML state diagrams map the canonical Asphalt Duell frontend and the
observed race-entry/exit boundary. English is the owner-selected reference.
The arrows to names ending in `Unknown` are placeholders for destinations
that have not been observed; they do not claim that the original displays a
screen with that name. Each visible control is represented, including controls
whose behavior still needs a capture. See the
[frontend investigation](../analysis/evidence/FRONTEND-INVESTIGATION.md) for
run IDs, input sequences, captures, language, hashes, sound findings, and
limits. The map is not complete while any such route remains unresolved.

## End-to-end route overview

This overview connects the separately detailed state machines below. It shows
the observed paths and return points. Labels mark additional branches derived
from instructions. The detailed diagrams give the controls and unresolved
branches.

```mermaid
stateDiagram-v2
    [*] --> Launcher
    Launcher --> EnglishIntro: select English, Start passes /s:0
    EnglishIntro --> MainMenu: pointer skip with existing profile
    EnglishIntro --> FirstRunPrompt: key skip with empty profile
    EnglishIntro --> MainMenu: natural end with existing profile

    MainMenu --> Drivers: Drivers
    MainMenu --> About: About
    MainMenu --> Options: Options
    MainMenu --> DriverPicker: Single Player
    MainMenu --> MultiplayerEntry: Multiplayer
    MainMenu --> [*]: Quit closes application
    Drivers --> MainMenu: Done!
    About --> MainMenu: Ok
    Options --> MainMenu: Done! or Cancel

    DriverPicker --> SinglePlayerSetup: Ok with Player selected
    DriverPicker --> MainMenu: Cancel
    SinglePlayerSetup --> TimeTrialCarSelector: Time Trial, then Ok
    TimeTrialCarSelector --> CourseSelector: Buy car, affordable Micro
    CourseSelector --> TimeTrialRace: Ok
    CourseSelector --> CourseExitPrompt: Cancel
    CourseExitPrompt --> CourseSelector: No
    CourseExitPrompt --> MainMenu: Yes; process remains active
    TimeTrialRace --> TimeTrialPause: Esc
    TimeTrialPause --> TimeTrialRace: Ok resumes or Start again retries
    TimeTrialPause --> CourseSelector: Cancel race
    TimeTrialRace --> TimeTrialFinishUnknown: normal lap completion; return not captured

    SinglePlayerSetup --> SinglePlayerChampionshipOptions: New Championship, then Ok
    SinglePlayerChampionshipOptions --> SinglePlayerChampionshipCarSelector: Easy, then Ok
    SinglePlayerChampionshipCarSelector --> ChampionshipMenu: Buy selected car

    MultiplayerEntry --> SplitScreen: Ok with default local players and no network
    SplitScreen --> VersusOptions: Versus-Mode, then Ok
    SplitScreen --> FunModeOptions: Fun-Modes, then Ok
    VersusOptions --> LocalModeCarSelector: Ok
    FunModeOptions --> LocalModeCarSelector: Ok
    VersusOptions --> MainMenu: Cancel, then Yes
    FunModeOptions --> MainMenu: Cancel, then Yes
    LocalModeCarSelector --> LocalModeGameMenu: Buy car
    LocalModeGameMenu --> VersusCourseSelector: Start Versus
    VersusCourseSelector --> VersusRace: Ok with one local player
    VersusRace --> VersusPause: Escape
    VersusPause --> VersusRace: Resume
    VersusPause --> VersusResults: Cancel race (static)
    VersusRace --> VersusResults: Finish and runout
    VersusResults --> VersusOverallRating: Ok
    VersusOverallRating --> LocalModeGameMenu: Ok
    SplitScreen --> MultiplayerChampionshipOptions: Championship, then Ok
    MultiplayerChampionshipOptions --> MultiplayerCarSelector: Medium, then Ok
    MultiplayerCarSelector --> ChampionshipMenu: Buy initial Micro
    ChampionshipMenu --> ChampionshipRace: Start
    ChampionshipMenu --> Garage: Upgrade
    ChampionshipMenu --> MenuCarSelector: Select car
    ChampionshipMenu --> MenuOptions: Options
    ChampionshipMenu --> DriverConfiguration: Controls
    ChampionshipMenu --> ChampionshipExitPrompt: Quit
    Garage --> ChampionshipMenu: Ok
    MenuCarSelector --> ChampionshipMenu: Cancel
    MenuOptions --> ChampionshipMenu: Done! or Cancel
    DriverConfiguration --> ChampionshipMenu: Cancel
    ChampionshipExitPrompt --> ChampionshipMenu: No
    ChampionshipExitPrompt --> MainMenu: Yes; process remains active
    ChampionshipRace --> ChampionshipPause: Esc
    ChampionshipRace --> RaceResults: Finish and runout
    ChampionshipPause --> RaceResults: Cancel race
    ChampionshipPause --> ChampionshipRace: Ok
    RaceResults --> OverallRating: Ok
    OverallRating --> ChampionshipMenu: Ok, races 1 to 9
    OverallRating --> NotQualified: Ok after race 10 with eliminated drivers
    NotQualified --> NotQualified: Really bad! with more notices
    NotQualified --> MainMenu: Last notice with no qualifiers
    NotQualified --> NewLeague: Remaining qualifier in A through G (Hard A observed)
    NotQualified --> ChampionshipEnding: Remaining winner in H (two local players observed)
    OverallRating --> NewLeague: Ok after race 10 qualified in A through G
    OverallRating --> ChampionshipEnding: Win H without eliminations (Single Player observed)
    ChampionshipEnding --> MainMenu: Return from last film (Single Player observed)
    NewLeague --> ChampionshipMenu: Ok for next league
    SinglePlayerSetup --> ChampionshipMenu: Load Championship (saved game), then Ok
    SinglePlayerSetup --> SavegameLostPrompt: New Championship over a saved game, then Ok
    SavegameLostPrompt --> SinglePlayerSetup: No
    SavegameLostPrompt --> SinglePlayerChampionshipOptions: Yes; save erased
```

The English Main-menu Quit edge closes the process. Confirmation `Yes`
actions from the course selector and Championship game menu instead return to
Main while the process remains active. The German-only intro first-driver
arrival, English deletion-triggered first-driver flow, setup and Championship
confirmation contexts, and all unresolved transitions are detailed below.

## Native frontend and Time Trial process route

The native executable uses the pinned English DAT entry directly; its launcher
language is fixed to English. Startup plays the entry-358 intro
with its soundtrack, paced and skipped by the original rule
([intro evidence](../analysis/evidence/FRONTEND-INTRO-DECODER.md#pacing-audio-and-skip-rule)):
it proceeds to Main, or to the first-driver prompt when the profile has no
driver, after a key press, a left-button release or the last frame. That
startup prompt covers an unfilled driver list with `Done!` focused. The
320x168-to-640x480 presentation is native behavior. `NativeRaceWindow` is entered and
returned from by a function call in the same process; it is not a child process.

```mermaid
stateDiagram-v2
    [*] --> NativeEnglishIntro: launch mini-car-racing; English is fixed
    state NativeEnglishIntro {
        [*] --> IntroFrame
        IntroFrame --> IntroFrame: frame n due at n*50 ms; two periods late is dropped
    }
    NativeEnglishIntro --> NativeMain: key press or left release skips
    NativeEnglishIntro --> NativeMain: last frame (3650th) handled
    NativeEnglishIntro --> NativeFirstDriverPrompt: same events, profile without drivers
    NativeEnglishIntro --> NativeProcessExit: window close
    NativeMain --> NativeDriverPicker: Single Player
    NativeDriverPicker --> NativeSinglePlayerSetup: Player, Ok
    NativeSinglePlayerSetup --> NativeTimeTrialSetup: Time Trial, Ok
    NativeTimeTrialSetup --> NativeCourseSelector: Buy car, default Micro
    NativeCourseSelector --> NativeRaceWindow1: Ok; same PID
    NativeRaceWindow1 --> NativePause1: Escape
    NativePause1 --> NativeCourseSelectorAfterCancel: Cancel race
    NativeCourseSelectorAfterCancel --> NativeRaceWindow2: next course, Ok; same PID
    NativeRaceWindow2 --> NativePause2: Escape
    NativePause2 --> NativeFrontend: Cancel race; frontend resumes in same PID
    note right of NativeEnglishIntro
        Video is DAT 358; menu focus uses DAT 192; panel slide-in uses DAT 193.
        Native intro canvas: 320x168 centered in a 640x480 window.
    end note
```

The smoke command is:

```sh
xvfb-run -a python3 analysis/scripts/mcr-native-frontend-smoke.py
```

It verifies the in-process Time Trial launch, pause, cancel, course change and
second launch with local assets, after exercising the intro key-skip route.
Use `--natural-intro-only` to wait for the entire video/audio stream and verify
that it reaches Main without input. The MSD asset test decodes all 3,650 entry-
358 frames. These checks do not establish original/native pixel, timing, or
audible parity. The native frontend plays DAT 192 on focus changes and key
presses, 193 when a left-hand panel opens and 194 after the volume slider;
original queue evidence and limitations are in the
[audio note](../analysis/evidence/FRONTEND-AUDIO.md). Keys move the focus in
template order without wrapping, Enter activates on release and Escape clicks
the screen's control 2 or does nothing
([keyboard note](../analysis/evidence/FRONTEND-KEYBOARD.md)); the route
diagrams do not repeat these edges.

## Route index

| Route group | Mermaid map | Current evidence boundary |
| --- | --- | --- |
| Launcher language, process start, and intro | [Launcher language and process start](#launcher-language-and-process-start) | English selection and `/s:0` launch observed; launcher Cancel, Instructions, DirectX, and natural intro completion remain unresolved. |
| First run, drivers, main menu, About, Options, and exit | [Startup, profile, and main menu](#startup-profile-and-main-menu) | Observed English paths are mapped; remaining name editing, profile persistence, and first-run-from-intro behavior remain open. |
| Single Player, Time Trial setup, course selection, race pause, and cancellation | [Single-player setup and Time Trial lifecycle](#single-player-setup-and-time-trial-lifecycle) | Observed selection, arrow/Random controls, selector Cancel prompt outcomes, retry, resume, cancellation, and one-lap completion are mapped; course IDs, post-finish UI, and the Pause `Quit` wording remain open. |
| Multiplayer, Championship, garage, results, and rating | [Multiplayer and Championship lifecycle](#multiplayer-and-championship-lifecycle) | Championship has ordinary finishes on all three difficulties, promotions and final outcomes. Some secondary controls, network play and timing still need checks. |
| Historical German startup, Single Player, Time Trial, and Options | [Historical German path observations](#historical-german-path-observations) | Captured intro, first-driver, Time Trial cancellation/re-entry, and Options Cancel paths are retained as historical evidence; other visible controls stay explicit gaps. |

Every route observed so far is represented in one of these UML maps, including
visible controls whose destinations have not been captured. `Unknown` nodes
are explicit investigation gaps; this index does not claim that every
reachable original route has already been explored. Edges describe the
observed action and any known selection or profile guard. Sound triggers and
unmeasured persistence effects remain part of the open evidence work and are
not implied by an edge whose label omits them.

## Launcher language and process start

```mermaid
stateDiagram-v2
    [*] --> Launcher
    Launcher --> LauncherDeutsch: initial combo displayed Deutsch in one capture
    Launcher --> LanguageList: open language combo
    LanguageList --> LauncherEnglish: select English (launcher route observed)
    LanguageList --> LauncherGermanUnknown: select Deutsch (option visible, route not followed)
    LauncherEnglish --> EnglishGame: click Start; CreateProcessA passes /s:0 (observed)
    LauncherEnglish --> DirectXSetupUnknown: click DirectX 6.0 (not activated)
    LauncherEnglish --> ManualUnknown: click Instructions / Anleitung
    LauncherEnglish --> LauncherCancelUnknown: click Cancel / Abbrechen
    EnglishGame --> Intro: process starts the original intro (observed)
    Intro --> Intro: later intro scenes captured through 115 seconds
    Intro --> MainMenuUnknown: natural completion (not reached in 120-second bound)
```

The pinned launcher is now part of the runtime evidence. Its combo showed
`Deutsch` initially in one run. Opening it showed `English` and `Deutsch`;
selecting `English` changed the visible launcher labels to English. Clicking
`Start` launched the pinned game with command line `Y:\\ /s:0`, and the English
intro began. The game consumes `/s:0` to select the English language bank.
`DirectX 6.0`, `Instructions` / `Anleitung`, and `Cancel` / `Abbrechen` are
visible launcher controls whose routes remain open. The DirectX button was not
activated because it may execute an installer. The natural intro had not
finished by the last capture at 115 seconds; its main-menu destination remains
unverified on this launcher path. See the launcher run IDs and capture details
in the [investigation evidence](../analysis/evidence/FRONTEND-INVESTIGATION.md).

## Startup, profile, and main menu

```mermaid
stateDiagram-v2
    [*] --> Intro
    Intro --> MainMenu: key press or left release, existing profile (English observed for click and key)
    Intro --> FirstRunPrompt: key press, empty profile (English observed)
    Intro --> MainMenu: last frame, existing profile (static; German bracket)
    Intro --> FirstRunPrompt: last frame, no profile (static; German bracket)

    FirstRunPrompt --> NameEditor: Ok (German reference only)
    FirstRunPrompt --> FirstRunPromptDismissUnknown: close or other input (no visible Cancel button observed)
    NameEditor --> DriverConfiguration: finish default name Player (German reference only)
    NameEditor --> NameEditingUnknown: text editing or Cancel
    DriverConfiguration --> Drivers: Ok after New Driver; create selected Player row (English route observed)
    DriverConfiguration --> DriverBindingCapture: click Throttle, Left, Right, Brake, Extra, Rear Weapon, or Front Weapon 1/2/3
    DriverBindingCapture --> DriverConfiguration: press a key; displayed binding changes (English route observed)
    DriverConfiguration --> DriverConfiguration: Default restores the original nine bindings (English route observed from Controls)
    DriverConfiguration --> Drivers: Cancel after opening from Controls (English route observed)
    DriverConfiguration --> Drivers: Cancel after New Driver; create selected Player row (English route observed)
    DriverConfiguration --> MainMenu: unchanged Cancel in first-driver flow; driver kept (English route observed)
    DriverConfiguration --> CancelChangesPrompt: Cancel after a binding change (English route observed)
    CancelChangesPrompt --> DriverConfiguration: No, edit kept
    CancelChangesPrompt --> Drivers: Yes, from Controls
    CancelChangesPrompt --> MainMenu: Yes, in first-driver flow

    DriverDeleteConfirmation --> Drivers: No (English route observed; existing Player retained)
    DriverDeleteConfirmation --> FirstRunPrompt: Yes, when deleting the only driver (English route observed)
    FirstRunPrompt --> FirstRunNameEditor: Ok (English route observed)
    FirstRunNameEditor --> FirstDriverConfiguration: Done! with default Player (English route observed)
    FirstDriverConfiguration --> MainMenu: Ok (English route observed in bounded first-driver flow)

    MainMenu --> DriverPicker: Single Player (English route observed)
    MainMenu --> MultiplayerEntry: Multiplayer (English route observed)
    MainMenu --> Drivers: Drivers (English route observed)
    MainMenu --> GlobalOptions: Options (English route observed)
    MainMenu --> About: About (English route observed)
    MainMenu --> [*]: Quit (English route observed; clean process exit)

    About --> MainMenu: Ok (English route observed)

    Drivers --> NewDriverNameEditor: New Driver (English route observed)
    Drivers --> DriverConfiguration: Controls (English route observed)
    Drivers --> DriverDeleteConfirmation: Delete (English route observed)
    Drivers --> MainMenu: Done! (English route observed)
    Drivers --> Drivers: select occupied driver row; empty-row effect unresolved
    NewDriverNameEditor --> NewDriverNameEditor: type a character; Player becomes PlayerX (English route observed)
    NewDriverNameEditor --> NewDriverNameEditor: Backspace removes the last character (English route observed)
    NewDriverNameEditor --> DriverConfiguration: Done! with current text; default Player and typed PlayerX observed
    NewDriverNameEditor --> Drivers: Cancel (English route observed; Player row unchanged)

    GlobalOptions --> GlobalOptions: select Normal, Good, or Excellent Car Graphics; toggle Realistic car shadow; adjust Sound-Volume
    GlobalOptions --> MainMenu: Done! (English route observed)
    GlobalOptions --> MainMenu: Cancel; discard changes (English route observed)
```

The main menu labels above were captured using the launcher's English `/s:0`
argument directly. The English Drivers panel shows Player, seven `<Empty>`
rows, `New Driver`, `Controls`, `Delete`, and `Done!`. New Driver opens a
name editor with default text `Player`, `Cancel`, and `Done!`. Done opens
`Configuration for Player`, which shows Throttle (`UP`), Left (`LEFT`), Right
(`RIGHT`), Brake (`DOWN`), Extra (`SPACE`), Rear Weapon (`L ALT`), Front
Weapon 1 (`LCTRL`), Front Weapon 2 (`LSHIFT`), Front Weapon 3 (`CAPS`), and
`Ok`, `Default`, `Cancel`. Typing `X` changes the name to `PlayerX`; accepting
the editor and configuration adds a `PlayerX` row to Drivers. Backspace
removes the last character (a later run; see the
[investigation](../analysis/evidence/FRONTEND-INVESTIGATION.md)). Clicking
configuration `Ok` adds another Player row in Drivers; clicking Drivers
`Done!` returns to Main. This bounded creation flow accepts a duplicate
`Player` name. Selecting `Controls` opens the same configuration panel.
Clicking any of its nine binding buttons waits for a key; a pressed key then
replaces the displayed binding. `Default` restores the original nine
bindings. `Cancel` returns to Drivers when opened from Controls. These
actions were verified with disposable settings; the Controls-context profile
file remained identical to its fixture afterward. `Ok` after opening through
New Driver adds a Player row. `Cancel` from that creation context also
returns to Drivers with a new Player row selected; the resulting profile
change is recorded in the investigation evidence. The New Driver name
editor's `Cancel` returns to Drivers with its existing Player row unchanged.
Selecting `Delete` opens
`Really delete driver?` with `Yes` and `No`. `No` returns to Drivers with the
Player still present. `Yes` on the only Player removes all occupied rows and
opens `Please create your first driver!`; its `Ok` opens a name editor with
`Player` prefilled and `Cancel` disabled. `Done!` opens `Configuration for
Player`; `Ok` reached Main in the sampled first-driver flow. The transient
interval between the configuration click and Main was not sampled. The name is
limited to 16 characters and 120 pixels; other editing keys were not
established. `Cancel` there behaves as from Controls, returning to Main with
the driver kept; its `Default` remains open.
The Options panel shows `Car Graphics` (`Normal`, `Good`,
`Excellent`), `Realistic car shadow`, `Sound-Volume`,
`Cancel`, and `Done!`. Both Done and Cancel returned to Main in English. When
Normal then Excellent graphics, realistic shadow on, and a low volume value
were selected, Cancel returned to Main; reopening Options restored the prior
Good, shadow-off, full-volume display. This observes Cancel discarding those
control changes. A separate route accepted Excellent, shadow on, and low
volume with Done; reopening Options in the same process retained those
selections. Persistence across application restart and effects outside the
panel remain open. The German Options route is shown separately below.
`FirstRunPrompt`, `NameEditor`, and `DriverConfiguration`
are semantic names for screens observed in the German reference; English
first-run labels and routes remain open except for the English
deletion-triggered first-driver flow above. The English main-menu `Quit`
control was activated in run `20261126T214800Z-556908`: the screen was still
Main at 46 seconds, the Quit button was clicked at (80, 413) at 47 seconds,
and the 100 ms capture burst showed a black display by its final frame. The
isolated runner returned status 0 before its bound. No confirmation appeared
in the sampled frames. This supports a direct close route; a brief sub-frame
dialog cannot be ruled out. Closing the application from an active race remains
untested.

### Historical German path observations

```mermaid
stateDiagram-v2
    [*] --> GermanEntry
    GermanEntry --> GermanIntroExistingProfile: existing profile
    GermanEntry --> GermanIntroNoProfile: no profile
    GermanIntroExistingProfile --> GermanMainMenu: left-click skip or no input; Main visible by 195s
    GermanIntroNoProfile --> GermanFirstDriverPrompt: left-click skip or no input; prompt visible by 195s
    GermanFirstDriverPrompt --> GermanNameEditor: Ok
    GermanNameEditor --> GermanDriverConfiguration: Fertig! with default Player
    GermanDriverConfiguration --> GermanFirstDriverUnknown: binding buttons, Ok, Standard, or Abbrechen

    GermanMainMenu --> GermanOptions: Optionen
    GermanOptions --> GermanMainMenu: Abbrechen (observed)
    GermanOptions --> GermanOptions: adjust Auto-Darstellung, Realer Schatten, or Lautstärke
    GermanOptions --> GermanOptionsApplyUnknown: Fertig!
    GermanMainMenu --> GermanDriverPicker: Einzelspieler
    GermanMainMenu --> GermanOtherEntryUnknown: Mehrspieler, Fahrer, Info, or Beenden
    GermanDriverPicker --> GermanSinglePlayerSetup: Ok with Player selected
    GermanDriverPicker --> GermanPickerUnknown: other rows or Abbrechen
    GermanSinglePlayerSetup --> GermanVehicleSelector: select Zeitfahren, then Ok
    GermanSinglePlayerSetup --> GermanSetupUnknown: Neue Meisterschaft, Meisterschaft laden, Abbrechen, or profile controls
    GermanVehicleSelector --> GermanCourseSelector: Auto kaufen with Micro selected
    GermanVehicleSelector --> GermanVehicleUnknown: vehicle arrows or Abbrechen
    GermanCourseSelector --> GermanTimeTrial: Ok with initial Liga A
    GermanCourseSelector --> GermanCourseUnknown: four arrows, Zufall, or Abbrechen
    GermanTimeTrial --> GermanPause: Win32 Escape scan-code hold
    GermanPause --> GermanCourseSelector: Rennen abbrechen; Liga A visible later
    GermanPause --> GermanPauseActionUnknown: Rennen neu starten or Ok
    GermanCourseSelector --> GermanSecondTimeTrialUnknown: click >, then Ok; different scenery observed
```

This diagram preserves historical German captures separately from the selected
English baseline. It records both intro arrivals (an existing profile reached
Main; no profile reached the first-driver prompt), the observed first-driver
prompt and name-editor steps, and the German Single Player route through a
League A Time Trial. In the race, Win32 Escape opened `Pause`; `Rennen
abbrechen` returned to the course selector, and `>` followed by `Ok` started a
second race with different scenery in the same process. Exact course IDs,
transition timing, audio, and persistence were not measured. The German Options
panel showed `Auto-Darstellung` choices `Normal`, `Gut`, and `Ausgezeichnet`,
`Realer Schatten`, `Lautstärke`, `Abbrechen`, and `Fertig!`; only `Abbrechen`
returning to Main was observed. The other named German controls remain open
unless an English equivalent has its own observed edge in the English maps.
These labels are retained as evidence and do not define the selected language
or native interface text.

## Single-player setup and Time Trial lifecycle

```mermaid
stateDiagram-v2
    [*] --> DriverPicker: from MainMenu / Single Player
    DriverPicker --> DriverPicker: change selected driver (selection behavior open)
    DriverPicker --> SinglePlayerSetup: Ok, Player selected (English route observed)
    DriverPicker --> DriverPicker: select an empty row; its highlight becomes red (English route observed)
    DriverPicker --> DriverPicker: Ok while an empty row is selected; no transition (English route observed)
    DriverPicker --> DriverPickerRowUnknown: select another occupied row
    DriverPicker --> MainMenu: Cancel (English route observed)

    SinglePlayerSetup --> SinglePlayerSetup: select New Championship, Load Championship, or Time Trial
    SinglePlayerSetup --> VehicleSelector: Ok, Time Trial selected (English route observed)
    SinglePlayerSetup --> ChampionshipOptions: Ok, New Championship selected (English route observed)
    SinglePlayerSetup --> ChampionshipMenu: Ok, Load Championship selected (saved game; English route observed)
    SinglePlayerSetup --> SavegameLostPrompt: Ok, New Championship over a saved game (English route observed)
    SavegameLostPrompt --> SinglePlayerSetup: No (English route observed)
    SavegameLostPrompt --> ChampionshipOptions: Yes, save erased (English route observed)
    SinglePlayerSetup --> ReallyExitGame: Cancel (English route observed)
    SinglePlayerSetup --> SinglePlayerSetup: click profile graphic; next emblem / car paint (English route observed)
    ChampionshipOptions --> ReallyExitGame: Cancel after Single Player / New Championship (English route observed)
    ReallyExitGame --> ChampionshipOptions: No after Championship Options Cancel (English route observed)
    ReallyExitGame --> SinglePlayerSetup: No after setup Cancel (English route observed)
    ReallyExitGame --> SinglePlayerChampionshipCarSelector: No after car-selector Cancel (English route observed)
    ReallyExitGame --> MainMenu: Yes from observed Single Player setup, Championship Options, or Championship car-selector contexts (process remains active)
    ChampionshipOptions --> ChampionshipOptions: select Easy, Medium, or Hard (English route observed)
    ChampionshipOptions --> SinglePlayerChampionshipCarSelector: Ok, Easy selected (English route observed)
    SinglePlayerChampionshipCarSelector --> SinglePlayerChampionshipCarSelector: right arrow; Micro 9800 to next car 10000, then Streetcruiser 15000 (English route observed)
    SinglePlayerChampionshipCarSelector --> SinglePlayerChampionshipCarSelector: left arrow; returned from Streetcruiser 15000 to prior car 10000 (English route observed)
    SinglePlayerChampionshipCarSelector --> ChampionshipMenu: Buy car at 10000 with 11500 funds; Gamemenü shows 1500 credits (English route observed)
    SinglePlayerChampionshipCarSelector --> ReallyExitGame: Cancel (English route observed)

    VehicleSelector --> VehicleSelector: right twice selects second car then Streetcruiser; left returns to second (English route observed)
    VehicleSelector --> VehicleNavigationUnknown: other cars, boundaries and direct selection remain unobserved
    VehicleSelector --> CourseSelector: Buy car, Micro selected and affordable (English route observed)
    VehicleSelector --> ReallyExitGame: Cancel opens confirmation (English route observed)
    ReallyExitGame --> TimeTrialVehiclePromptOutcomeUnknown: No or Yes from Time Trial car selector not sampled

    CourseSelector --> CourseSelector: double-left arrow; stage resets to first and league decrements, clamped at A (instructions; initial English boundary observed)
    CourseSelector --> CourseSelector: single-left arrow; remains on League A in sample (English route observed)
    CourseSelector --> CourseSelector: single-right arrow; changes preview within League A (English route observed)
    CourseSelector --> CourseSelector: double-right arrow; stage resets to first and league increments, clamped at G (instructions; English A to B observed)
    CourseSelector --> CourseSelector: Random; selection displays League F (English route observed)
    CourseSelector --> TimeTrialRace: Ok, initial League A selection (English route observed)
    CourseSelector --> ReallyExitGame: Cancel opens prompt (English route observed)
    ReallyExitGame --> CourseSelector: No after CourseSelector Cancel; League A remains selected (English route observed)
    ReallyExitGame --> MainMenu: Yes after CourseSelector Cancel; process remains active (English route observed)

    TimeTrialRace --> TimeTrialPause: Esc scan code delivered by Win32 SendInput (English route observed)
    TimeTrialRace --> TimeTrialLapComplete: start line crossed; completed_laps=1 at sim tick 3228 (English reference telemetry)
    TimeTrialLapComplete --> TimeTrialPostRaceUnknown: post-finish UI/return not captured
    TimeTrialRace --> ApplicationCloseUnknown: close application
    TimeTrialPause --> CourseSelector: Cancel race (English route observed; transition interval unsampled)
    TimeTrialPause --> TimeTrialRace: Start again; same course restarts and clock returns near zero (English route observed)
    TimeTrialPause --> TimeTrialRace: Ok; resumes active race and clock advances (English route observed)
    TimeTrialPause --> PauseInputUnknown: Esc or other keyboard input while paused (not captured)
    TimeTrialPause --> PauseQuitActionUnknown: objective-required Quit wording; no separate Quit control visible in sampled English Pause
    CourseSelector --> TimeTrialRace: Ok after cancellation, same process (German reference observation)
```

In the English reference, `Choose driver:` and `Player` selected lead through
`Ok` to `Single Player`. Selecting an `<Empty>` row moves the red selection
highlight to that row; clicking `Ok` with it selected leaves the picker open.
`Cancel` returns to Main. Selecting `New Championship` and pressing `Ok` opens
the `Championship Options` panel with Medium selected. Cancel there opens
`Really exit game?`; No returns to Championship Options, while Yes returns to
Main and leaves the process running. Cancel on the Single Player setup opens
the same prompt; No returns to setup and Yes returns to Main. The
Multiplayer route's Cancel on Championship Options opens the same prompt, with
the same `No` and `Yes` outcomes.
Clicking the setup's profile emblem changed its displayed image in the
immediate capture burst (cycle and meaning:
[emblem evidence](../analysis/evidence/FRONTEND-EMBLEM.md)). Selecting
Easy and pressing `Ok` opens a Championship `Choose your car` panel for
Player; the capture shows Old car 0, Money 11500, Total money 11500, and the
initial Micro priced at 9800. The right arrow advanced to another car priced
at 10000 and described as `Small car, fast, but bad wheels.`; another right
showed Streetcruiser at 15000, and left returned to the 10000 car. Buying it
changed the displayed balance to 1500 and opened `Gamemenü`. Cancel opened
`Really exit game?`; No returned to the car selector, and Yes returned to Main
while leaving the process active. The complete car range, arrow wrapping, and
profile persistence remain open. Selecting `Time Trial` and then `Ok` opens `Choose your
car`; buying the initially selected `Micro` opens `Select a course`; `Ok`
starts a League A Time Trial. A Win32 Escape scan code opens the English Pause
panel. It shows `Start again`, `Cancel race`, and `Ok`. In English Time Trial
run `20261127T025748Z-837150`, `Start again` restarted the same course
with its displayed clock near zero; a second Escape reopened Pause. Clicking
`Ok` returned to the active race and the displayed clock advanced. These
observations verify the visible race/timer transition, not every simulation
or audio reset detail. `Cancel race` returns to the course selector by the
later sample; the immediate transition interval was not captured, so a
transient confirmation remains possible. The sampled English Pause has no
separate `Quit` control. The objective's `Quit` wording is therefore kept as
an explicit unresolved route in the UML rather than assumed equivalent to
`Cancel race`. A second race began in the same original process after the
returned selector's `>` arrow and `Ok` in the German reference; exact course
IDs and English repetition remain open. English run
`20261127T040938Z-871809` exercised each course arrow: the sample stayed in
League A after double-left and single-left, the single-right changed the
preview within League A, and double-right displayed League B. `Random`
displayed a League F selection. The selected course IDs and boundary behavior
remain unknown. `Cancel` opened `Really exit game?`; clicking `No` returned to
the League A course selector, while clicking `Yes` returned to Main and left
the process active. The No and Yes routes were observed in separate English
runs `20261127T041558Z-874813` and `20261127T041943Z-877170`. In English run
`20261127T035917Z-866928`, the Time Trial reference trace crossed the start
line and changed `completed_laps` to 1 at simulation tick 3228. The final
captured frame at tick 3467 still shows the race scene with the car stationary;
the capture harness ended before a post-race screen or return transition was
recorded. Thus lap completion is observed, while the finish presentation,
return destination, and retained-selection state remain open.

## Multiplayer and Championship lifecycle

```mermaid
stateDiagram-v2
    [*] --> MultiplayerEntry: from MainMenu / Multiplayer
    MultiplayerEntry --> MultiplayerEntry: second Local Players selector, or Network Connection TCP/IP (English observed)
    MultiplayerEntry --> MultiplayerEntry: any Local Players selector row
    MultiplayerEntry --> LocalPlayersRefused: Ok with no driver or a driver twice
    LocalPlayersRefused --> MultiplayerEntry: Ok
    MultiplayerEntry --> NetworkSessions: Ok with TCP/IP (native DirectPlay, loopback)
    NetworkSessions --> MultiplayerEntry: Cancel, TCP/IP kept
    NetworkSessions --> NetworkLobby: Create
    NetworkSessions --> NetworkClientLobby: Join, second instance only
    NetworkLobby --> NetworkOptions: Ok, Championship, Versus or Fun
    NetworkLobby --> NetworkLobbyExitPrompt: Cancel
    NetworkLobbyExitPrompt --> NetworkLobby: No
    NetworkLobbyExitPrompt --> MainMenu: Yes (inferred from the options box)
    NetworkOptions --> LocalModeCarSelector: Ok, then game menu with chat panel
    NetworkOptions --> MainMenu: Cancel, Yes (Versus and Fun)
    NetworkRace --> NetworkRacePanel: Escape
    NetworkRacePanel --> NetworkRace: Ok or Ready!
    NetworkRacePanel --> MainMenu: Quit Game, Yes
    NetworkClientLobby --> MainMenu: kicked or host quit, Ok
    MultiplayerEntry --> SplitScreen: Ok, No network (English observed, one to four local players)
    MultiplayerEntry --> MainMenu: Cancel (observed under builtin DirectPlay)

    SplitScreen --> SplitScreen: Versus-Mode, Fun-Modes, or an occupied emblem (English observed)
    SplitScreen --> ChampionshipOptions: Ok, Championship selected (English route observed)
    SplitScreen --> VersusOptions: Ok, Versus-Mode selected (English observed)
    SplitScreen --> FunModeOptions: Ok, Fun-Modes selected (English observed)
    SplitScreen --> SplitScreenExitPrompt: Cancel (English observed)
    SplitScreenExitPrompt --> SplitScreen: No (English observed)
    SplitScreenExitPrompt --> MainMenu: Yes (English observed)

    VersusOptions --> VersusOptions: Easy, Hard, Laps, Computer, Money (English observed)
    VersusOptions --> OptionsExitPrompt: Cancel (English observed)
    FunModeOptions --> FunModeOptions: game type, Score/Minutes, limit, Money (English observed)
    FunModeOptions --> OptionsExitPrompt: Cancel (English observed)
    OptionsExitPrompt --> VersusOptions: No, from Versus (English observed)
    OptionsExitPrompt --> FunModeOptions: No, from Fun-Modes (English observed)
    OptionsExitPrompt --> MainMenu: Yes (English observed from both)
    VersusOptions --> LocalModeCarSelector: Ok (English observed)
    FunModeOptions --> LocalModeCarSelector: Ok (English observed)
    LocalModeCarSelector --> LocalModeCarSelector: arrows wrap over eight cars (Versus observed)
    LocalModeCarSelector --> LocalModeSelectorExitPrompt: Cancel (Versus observed)
    LocalModeSelectorExitPrompt --> LocalModeCarSelector: No, shown car kept (Versus observed)
    LocalModeSelectorExitPrompt --> MainMenu: Yes (Time Trial and Championship observed)
    LocalModeCarSelector --> LocalModeGameMenu: Buy an affordable car (English observed)
    LocalModeGameMenu --> LocalModeCarSelector: Start, not the last player, opens the next player's selector
    LocalModeGameMenu --> VersusCourseSelector: Start, only or last player, Versus
    LocalModeGameMenu --> FunTrackSelector: Start, only or last player, Fun (Deathmatch observed)
    LocalModeGameMenu --> SplitChampionshipRace: Start, last player, Championship
    VersusCourseSelector --> LocalModeRace: Ok (observed)
    VersusCourseSelector --> LocalModeSelectorExitPrompt: Cancel
    FunTrackSelector --> LocalModeSelectorExitPrompt: Cancel
    LocalModeGameMenu --> ChampionshipGarage: Upgrade (Versus observed)
    LocalModeGameMenu --> ChampionshipMenuCarSelector: Select car (Versus observed)
    LocalModeGameMenu --> LocalModeDriverConfiguration: Controls (Versus observed)
    LocalModeDriverConfiguration --> LocalModeGameMenu: Cancel or Ok, no binding changed
    LocalModeGameMenu --> LocalModeGameOptions: Options (English observed)
    LocalModeGameOptions --> LocalModeGameMenu: Done! or Cancel (Versus observed)
    LocalModeGameMenu --> LocalModeExitPrompt: Quit (English observed)
    LocalModeExitPrompt --> LocalModeGameMenu: No (English observed)
    LocalModeExitPrompt --> MainMenu: Yes (Versus observed)

    ChampionshipOptions --> MultiplayerVehicleSelector: Ok, Medium selected (English route observed in Multiplayer path)
    ChampionshipOptions --> EasyChampionshipUnknown: Ok, Easy selected in Multiplayer context
    ChampionshipOptions --> HardChampionshipUnknown: Ok, Hard selected in Multiplayer context
    ChampionshipOptions --> ChampionshipOptionsCancelUnknown: Cancel in Multiplayer context

    MultiplayerVehicleSelector --> MultiplayerVehicleNavigationUnknown: change car or use arrows
    MultiplayerVehicleSelector --> ChampionshipMenu: Buy car, initial Micro (English route observed)
    MultiplayerVehicleSelector --> MultiplayerVehicleCancelUnknown: Cancel

    ChampionshipMenu --> ChampionshipRace: Start (English Multiplayer and Single Player New Championship routes observed)
    ChampionshipMenu --> ChampionshipGarage: Upgrade (English route observed)
    ChampionshipMenu --> ChampionshipMenuCarSelector: Select car (English route observed)
    ChampionshipMenu --> ChampionshipGameOptions: Options (English route observed)
    ChampionshipMenu --> DriverConfiguration: Controls; opens Configuration for Player (English route observed)
    DriverConfiguration --> ChampionshipMenu: Cancel from game-menu Controls (English route observed)

    DriverConfiguration --> ChampionshipMenu: Ok from game-menu Controls (observed, no binding changed)

    ChampionshipMenuCarSelector --> ChampionshipMenuCarSelector: arrows, owned car shown first with Buy car dimmed
    ChampionshipMenuCarSelector --> SelectorFundsDialog: Buy a car above Total money
    SelectorFundsDialog --> ChampionshipMenuCarSelector: Ok
    ChampionshipMenuCarSelector --> ChampionshipMenu: Buy another car; its garage is empty
    ChampionshipMenuCarSelector --> ChampionshipMenu: Cancel, no exit box

    ChampionshipGarage --> ChampionshipGarage: Weapons, Defense, or Special tab
    ChampionshipGarage --> ChampionshipGarage: list cell installs or raises an item, or shows its text
    ChampionshipGarage --> ChampionshipGarage: Buy mode, motor, armor, tire or filled slot gains a level
    ChampionshipGarage --> ChampionshipGarage: Sell mode, filled slot loses a level for half its price
    ChampionshipGarage --> ChampionshipGarage: swap buttons exchange front slots
    ChampionshipGarage --> GarageFundsDialog: unaffordable item or upgrade
    GarageFundsDialog --> ChampionshipGarage: Ok
    ChampionshipGarage --> ChampionshipMenu: Ok

    ChampionshipGameOptions --> ChampionshipGameOptions: adjust Car Graphics, Realistic car shadow, or Sound-Volume
    ChampionshipGameOptions --> ChampionshipMenu: Cancel (English route observed)
    ChampionshipGameOptions --> ChampionshipMenu: Done! (English route observed)
    ChampionshipMenu --> ReallyExitGame: Quit (English route observed; prompt shown)
    ReallyExitGame --> ChampionshipMenu: No from Championship game menu (English route observed)
    ReallyExitGame --> MainMenu: Yes from Championship game menu (English route observed; process remains active)

    ChampionshipRace --> ChampionshipPause: Esc scan code delivered by Win32 SendInput (English route observed in both Championship paths)
    ChampionshipRace --> RaceResults: Normal completion and runout (observed)
    ChampionshipPause --> RaceResults: Cancel race (Single Player and two local players observed)
    ChampionshipPause --> ChampionshipRace: Ok (observed)
    ChampionshipPause --> ChampionshipPauseInputUnknown: Esc or other keyboard input while paused (not captured)
    RaceResults --> OverallRating: Ok after finish or cancellation (observed)
    OverallRating --> ChampionshipMenu: Ok before race 10 (observed)
    OverallRating --> NotQualified: Ok after race 10 with eliminations (observed)
    NotQualified --> NotQualified: Really bad! with more notices (observed)
    NotQualified --> MainMenu: Really bad! after last elimination without survivors (observed)
    NotQualified --> NewLeague: Last notice with a qualifier in A through G (Hard A observed)
    NotQualified --> ChampionshipEnding: Last notice with a winner in H (two local players observed)
    OverallRating --> NewLeague: Ok after race 10 qualified (Easy A observed)
    OverallRating --> ChampionshipEnding: Win H without eliminations (Single Player observed)
    ChampionshipEnding --> MainMenu: Return from last film (Single Player observed)
    NewLeague --> ChampionshipMenu: Ok; League B (observed)
    SinglePlayerSetup --> ChampionshipMenu: Load Championship, Ok, after a league promotion (observed)
```

Post-race screens, the Load Championship condition and the garage hover texts
are in [post-race evidence](../analysis/evidence/FRONTEND-POSTRACE.md).
Ordinary New and Load sessions reach these panels through the shared race
session. The [Easy and Hard promotions](../analysis/evidence/MCR-15-PROGRESSION.md)
and [two-player cancellation](../analysis/evidence/MCR-15-ACCOUNTING.md#ten-race-cancellation-controls)
used inputs alone. The [terminal branch](../analysis/evidence/MCR-15-ENDING.md)
dispatches one film per winning local human. The frontend edge dump records
the destination after playback.

Versus, Fun-Mode and two-player routes and their edge table are recorded in
[multiplayer routes](../analysis/evidence/FRONTEND-MULTIPLAYER-ROUTES.md);
the session, lobby and network panel routes in
[network evidence](../analysis/evidence/FRONTEND-NETWORK.md). The address,
modem and serial dialogs are not run on the observed path.

Native notes: `versus_options` and `fun_options` follow the edges above. One to
four local players take turns at the selector and game menu
([local players](../analysis/evidence/FRONTEND-LOCAL-PLAYERS.md)). The last
player's Fun Start opens the "Fun tracks" course selector (11 tracks for each
of the three games; `Cancel` asks `Really exit game?`; observed). With TCP/IP the native routes open an
interface-specific session list and host or client lobby on Linux. See
[LAN instructions](MCR-16-LAN-REPORT.md) and the [paired observations](../analysis/evidence/MCR-16-NETWORK.md). The car selector, garage,
Select car, Controls, Options and Quit work in every local-mode session; the
Fun and split-screen Championship cases are inferred from the Versus and single
player observations. Their game-menu routes were later observed for two players
([local players](../analysis/evidence/FRONTEND-LOCAL-PLAYERS.md#game-menu-routes-in-split-screen-championship-and-fun-2026-11-30));
the coverage matrix has not been reclassified. Single-human Versus enters a live CPU race, and single-human Fun enters
a solo session. The last player's Championship Start launches the scheduled
race for one to four local players. Offline multi-human Versus and Fun remain
unsupported. Finishing or cancelling an offline circuit race opens Race
results and Overall Rating. Versus then returns to its game menu.
[Original UI evidence](../analysis/evidence/MCR-14-RESULTS.md#natural-versus-results)
covers one Versus finish. The [shared cancellation path](../analysis/evidence/MCR-15-ACCOUNTING.md#ten-race-cancellation-controls)
has input-only Championship observations and static Versus evidence. Keyboard input follows the
[keyboard note](../analysis/evidence/FRONTEND-KEYBOARD.md) (Enter moves a slider
to its minimum; arrows only move the focus); the sliders add no release sound.

The sampled Multiplayer panel has four local-player selectors, `Network
Connection` set to `No network`, `Cancel`, and `Ok`. Its default `Ok` opens
`Multiplayer Splitscreen`, where `Championship` is selected alongside
`Versus-Mode`, `Fun-Modes`, `Ok`, and `Cancel`. With Championship selected,
`Ok` opens `Championship Options`; `Medium` is selected by default, and
accepting it opens `Choose your car` for Player. Buying the initial Micro
opens `Gamemenü`, with `Start`, `Upgrade`, `Select car`, `Options`, `Controls`,
and `Quit`. Start enters a League A race; its Pause panel showed `Cancel
race` and `Ok`. This Start → race route was also followed from Single Player
New Championship after buying the 10000 car. A fixed-time Win32 Escape opened
Pause; `Cancel race` led to `Race results` by the next capture, `Ok` opened
`Overall Rating`, and its `Ok` returned to `Gamemenü` in the same process. On
that route the menu displayed 1500 credits before the race and 1700 after the
results/rating screens, with Points 0 and Rank `7/2.race`. The player
finished eighth. The later [accounting study](../analysis/evidence/MCR-15-ACCOUNTING.md)
established that eighth pays 200 credits and zero points, consistent
with that change. [Single Player persistence](../analysis/evidence/MCR-15-RESTORE.md)
occurs on promotion. The immediate interval after Cancel race in this
early capture remains unsampled.

Garage, car-selector and game-menu behaviour (all eight cars, items, prices,
level ladders, sales, swaps, money boxes and the local-mode routes) is recorded
in the [garage routes note](../analysis/evidence/FRONTEND-GARAGE-ROUTES.md); the
native frontend implements those edges. `Controls` was left without changing a
binding. The [later local routes](../analysis/evidence/MCR-15-LOCAL.md)
exercise Championship with one to four humans. The [race comparisons](../analysis/evidence/MCR-15-ACCOUNTING.md#completed-paired-comparisons)
cover Results and Rating after ordinary finishes on all three difficulties.
[Full seasons](../analysis/evidence/MCR-15-SEASONS.md) reach the final
league without a load. The offline implementation leaves local
multi-human Versus and Fun races open. The TCP/IP session owns its own roster.

## Route coverage rules

- Every arrow represents a user action, an observed transition, or a known
  visible control whose destination remains open. `Unknown` nodes are gaps,
  not invented game screens.
- A route is only marked observed when the destination was captured. A later
  screenshot does not rule out an unsampled confirmation or intermediate
  state.
- The diagrams show mouse actions where those were used. For screens outside
  the [keyboard note](../analysis/evidence/FRONTEND-KEYBOARD.md), keyboard
  navigation, focus movement, held inputs, exact hitboxes, repeat behavior, sound events,
  profile writes, and persistence must be mapped per control before coverage
  can be claimed.
- The routes currently captured are a partial subset of the complete frontend.
  Continue recursively from every unresolved control and add each confirmed
  state and edge here and in the evidence note.
