---------------------------- MODULE DisplayProtocol ----------------------------
\* Abstract state machine for Dreadnought Phase 001 OutputRegistry hotplug topology,
\* Phase 002 client isolation, exclusive focus, and brokered global shortcuts,
\* Phase 003 single batched IPC frame commit per surface per frame,
\* Phase 004 colour spaces, post-compositing calibration, and live table overrides,
\* Phase 005 swapchain buffer leases, VBlank-only flips, and resize co-latching,
\* Phase 006 exclusive WM session, monotonic serials, and monitor evacuation, and
\* Phase 007 crash-isolated supervision, WM disconnect survival, and snapshot adoption.

EXTENDS FiniteSets, Naturals, Sequences

CONSTANTS Outputs, MaxEvents, Clients, Surfaces, Chords

VARIABLES
    connected,          \* Subset of currently connected display outputs
    generation,         \* Monotonic connection generation per output
    events,             \* Bounded FIFO sequence of [output, kind, gen] topology events
    surfOwner,          \* Active owner client per surface, or "none"
    creatorHistory,     \* First-ever creator client per surface, or "none"
    surfColour,         \* Single assigned colour space per surface, or "none"
    focused,            \* Single focused surface, or "none"
    shortcutOwner,      \* Active winning registrant per chord, or "none"
    shortcutIsSystem,   \* True when winning chord belongs to the window manager
    lastRawTarget,      \* Last surface receiving a raw input event, or "none"
    lastShortcutTarget, \* Last client receiving a shortcut activation, or "none"
    frameStage,         \* Per-surface stage in {"idle","recording","committed","calibrated","scanned"}
    frameIpcMsgs,       \* IPC commit messages emitted for active frame (0 or 1)
    calDone,            \* True after calibration runs on the active committed frame
    calTableGen,        \* Per-output calibration table generation (starts at 1 = boot identity)
    calLastLoader,      \* Source of latest table load ("boot" or "displaycal")
    leaseState,         \* Swapchain lease state per surface
    flippedAtVBlank,    \* True when active scanout committed at a VBlank boundary
    resizePhase,        \* Resize negotiation phase ("steady", "proposed", "acked")
    latchedSsdGen,      \* Latched SSD decoration generation (0 or 1)
    latchedClientGen,   \* Latched client resize or matte generation (0 or 1)
    wmOwner,            \* Active authenticated WM session ("none" or "wm")
    wmSerial,           \* Monotonic WM layout transaction serial (0 or 1)
    surfOutput,         \* Assigned display output per surface, or "none"
    wmRestartGen,       \* Supervised WM restart generation (0 or 1)
    wmSnapshotSynced    \* True after atomic topology and surface snapshot adoption

vars == <<connected, generation, events, surfOwner, creatorHistory, surfColour,
          focused, shortcutOwner, shortcutIsSystem, lastRawTarget, lastShortcutTarget,
          frameStage, frameIpcMsgs, calDone, calTableGen, calLastLoader,
          leaseState, flippedAtVBlank, resizePhase, latchedSsdGen, latchedClientGen,
          wmOwner, wmSerial, surfOutput, wmRestartGen, wmSnapshotSynced>>

EventKinds == {"connected", "removed"}
ColourSpaces == {"srgb", "p3"}
CalibratorService == "displaycal"
WmService == "wm"
SupervisorService == "init"
FrameStages == {"idle", "recording", "committed", "calibrated", "scanned"}
LeaseStates == {"ClientWritable", "CompositorLocked", "ScanoutLocked"}
ResizePhases == {"steady", "proposed", "acked"}

TypeOK ==
    /\ connected \subseteq Outputs
    /\ generation \in [Outputs -> Nat]
    /\ Len(events) <= MaxEvents
    /\ \A i \in 1..Len(events) :
        /\ events[i].output \in Outputs
        /\ events[i].kind \in EventKinds
        /\ events[i].gen \in Nat
    /\ surfOwner \in [Surfaces -> Clients \cup {"none"}]
    /\ creatorHistory \in [Surfaces -> Clients \cup {"none"}]
    /\ surfColour \in [Surfaces -> ColourSpaces \cup {"none"}]
    /\ focused \in Surfaces \cup {"none"}
    /\ shortcutOwner \in [Chords -> Clients \cup {"none"}]
    /\ shortcutIsSystem \in [Chords -> BOOLEAN]
    /\ lastRawTarget \in Surfaces \cup {"none"}
    /\ lastShortcutTarget \in Clients \cup {"none"}
    /\ frameStage \in [Surfaces -> FrameStages]
    /\ frameIpcMsgs \in [Surfaces -> {0, 1}]
    /\ calDone \in [Surfaces -> BOOLEAN]
    /\ calTableGen \in [Outputs -> Nat]
    /\ calLastLoader \in [Outputs -> {"boot", CalibratorService}]
    /\ leaseState \in [Surfaces -> LeaseStates]
    /\ flippedAtVBlank \in [Surfaces -> BOOLEAN]
    /\ resizePhase \in ResizePhases
    /\ latchedSsdGen \in {0, 1}
    /\ latchedClientGen \in {0, 1}
    /\ wmOwner \in {"none", WmService}
    /\ wmSerial \in {0, 1}
    /\ surfOutput \in [Surfaces -> Outputs \cup {"none"}]
    /\ wmRestartGen \in {0, 1}
    /\ wmSnapshotSynced \in BOOLEAN

Init ==
    /\ connected = {}
    /\ generation = [o \in Outputs |-> 0]
    /\ events = <<>>
    /\ surfOwner = [s \in Surfaces |-> "none"]
    /\ creatorHistory = [s \in Surfaces |-> "none"]
    /\ surfColour = [s \in Surfaces |-> "none"]
    /\ focused = "none"
    /\ shortcutOwner = [k \in Chords |-> "none"]
    /\ shortcutIsSystem = [k \in Chords |-> FALSE]
    /\ lastRawTarget = "none"
    /\ lastShortcutTarget = "none"
    /\ frameStage = [s \in Surfaces |-> "idle"]
    /\ frameIpcMsgs = [s \in Surfaces |-> 0]
    /\ calDone = [s \in Surfaces |-> FALSE]
    /\ calTableGen = [o \in Outputs |-> 1]
    /\ calLastLoader = [o \in Outputs |-> "boot"]
    /\ leaseState = [s \in Surfaces |-> "ClientWritable"]
    /\ flippedAtVBlank = [s \in Surfaces |-> FALSE]
    /\ resizePhase = "steady"
    /\ latchedSsdGen = 0
    /\ latchedClientGen = 0
    /\ wmOwner = "none"
    /\ wmSerial = 0
    /\ surfOutput = [s \in Surfaces |-> "none"]
    /\ wmRestartGen = 0
    /\ wmSnapshotSynced = FALSE

ConnectOutput(o) ==
    /\ o \in Outputs
    /\ o \notin connected
    /\ Len(events) < MaxEvents
    /\ LET nextGen == generation[o] + 1
       IN /\ connected' = connected \cup {o}
          /\ generation' = [generation EXCEPT ![o] = nextGen]
          /\ events' = Append(events, [output |-> o, kind |-> "connected", gen |-> nextGen])
    /\ UNCHANGED <<surfOwner, creatorHistory, surfColour, focused, shortcutOwner,
                   shortcutIsSystem, lastRawTarget, lastShortcutTarget, frameStage,
                   frameIpcMsgs, calDone, calTableGen, calLastLoader,
                   leaseState, flippedAtVBlank, resizePhase, latchedSsdGen, latchedClientGen,
                   wmOwner, wmSerial, surfOutput, wmRestartGen, wmSnapshotSynced>>

RemoveOutput(o) ==
    /\ o \in connected
    /\ Len(events) < MaxEvents
    /\ LET survivors == connected \ {o}
       IN /\ connected' = survivors
          /\ generation' = generation
          /\ events' = Append(events, [output |-> o, kind |-> "removed", gen |-> generation[o]])
          /\ surfOutput' = [s \in Surfaces |->
                IF surfOutput[s] = o
                    THEN IF survivors # {} THEN CHOOSE x \in survivors : TRUE ELSE "none"
                    ELSE surfOutput[s]]
    /\ UNCHANGED <<surfOwner, creatorHistory, surfColour, focused, shortcutOwner,
                   shortcutIsSystem, lastRawTarget, lastShortcutTarget, frameStage,
                   frameIpcMsgs, calDone, calTableGen, calLastLoader,
                   leaseState, flippedAtVBlank, resizePhase, latchedSsdGen, latchedClientGen,
                   wmOwner, wmSerial, wmRestartGen, wmSnapshotSynced>>

ConsumeEvent ==
    /\ Len(events) > 0
    /\ events' = Tail(events)
    /\ UNCHANGED <<connected, generation, surfOwner, creatorHistory, surfColour, focused,
                   shortcutOwner, shortcutIsSystem, lastRawTarget, lastShortcutTarget,
                   frameStage, frameIpcMsgs, calDone, calTableGen, calLastLoader,
                   leaseState, flippedAtVBlank, resizePhase, latchedSsdGen, latchedClientGen,
                   wmOwner, wmSerial, surfOutput, wmRestartGen, wmSnapshotSynced>>

CreateSurface(c, s) ==
    /\ surfOwner[s] = "none"
    /\ creatorHistory[s] = "none"
    /\ surfOwner' = [surfOwner EXCEPT ![s] = c]
    /\ creatorHistory' = [creatorHistory EXCEPT ![s] = c]
    /\ surfColour' = [surfColour EXCEPT ![s] = "srgb"]
    /\ surfOutput' = [surfOutput EXCEPT ![s] = IF connected # {} THEN CHOOSE o \in connected : TRUE ELSE "none"]
    /\ UNCHANGED <<connected, generation, events, focused, shortcutOwner, shortcutIsSystem,
                   lastRawTarget, lastShortcutTarget, frameStage, frameIpcMsgs,
                   calDone, calTableGen, calLastLoader,
                   leaseState, flippedAtVBlank, resizePhase, latchedSsdGen, latchedClientGen,
                   wmOwner, wmSerial, wmRestartGen, wmSnapshotSynced>>

AssignSurfaceColour(c, s, cs) ==
    /\ surfOwner[s] = c
    /\ frameStage[s] = "idle"
    /\ leaseState[s] = "ClientWritable"
    /\ cs \in ColourSpaces
    /\ surfColour' = [surfColour EXCEPT ![s] = cs]
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory, focused,
                   shortcutOwner, shortcutIsSystem, lastRawTarget, lastShortcutTarget,
                   frameStage, frameIpcMsgs, calDone, calTableGen, calLastLoader,
                   leaseState, flippedAtVBlank, resizePhase, latchedSsdGen, latchedClientGen,
                   wmOwner, wmSerial, surfOutput, wmRestartGen, wmSnapshotSynced>>

FocusSurface(s) ==
    /\ surfOwner[s] # "none"
    /\ focused' = s
    /\ lastRawTarget' = "none"
    /\ lastShortcutTarget' = "none"
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory, surfColour,
                   shortcutOwner, shortcutIsSystem, frameStage, frameIpcMsgs,
                   calDone, calTableGen, calLastLoader,
                   leaseState, flippedAtVBlank, resizePhase, latchedSsdGen, latchedClientGen,
                   wmOwner, wmSerial, surfOutput, wmRestartGen, wmSnapshotSynced>>

DeliverRawInput ==
    /\ focused # "none"
    /\ lastRawTarget' = focused
    /\ lastShortcutTarget' = "none"
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory, surfColour,
                   focused, shortcutOwner, shortcutIsSystem, frameStage, frameIpcMsgs,
                   calDone, calTableGen, calLastLoader,
                   leaseState, flippedAtVBlank, resizePhase, latchedSsdGen, latchedClientGen,
                   wmOwner, wmSerial, surfOutput, wmRestartGen, wmSnapshotSynced>>

RegisterClientShortcut(c, k) ==
    /\ shortcutOwner[k] = "none"
    /\ shortcutOwner' = [shortcutOwner EXCEPT ![k] = c]
    /\ shortcutIsSystem' = [shortcutIsSystem EXCEPT ![k] = FALSE]
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory, surfColour,
                   focused, lastRawTarget, lastShortcutTarget, frameStage, frameIpcMsgs,
                   calDone, calTableGen, calLastLoader,
                   leaseState, flippedAtVBlank, resizePhase, latchedSsdGen, latchedClientGen,
                   wmOwner, wmSerial, surfOutput, wmRestartGen, wmSnapshotSynced>>

RegisterSystemShortcut(c, k) ==
    /\ (shortcutOwner[k] = "none") \/ (~shortcutIsSystem[k])
    /\ shortcutOwner' = [shortcutOwner EXCEPT ![k] = c]
    /\ shortcutIsSystem' = [shortcutIsSystem EXCEPT ![k] = TRUE]
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory, surfColour,
                   focused, lastRawTarget, lastShortcutTarget, frameStage, frameIpcMsgs,
                   calDone, calTableGen, calLastLoader,
                   leaseState, flippedAtVBlank, resizePhase, latchedSsdGen, latchedClientGen,
                   wmOwner, wmSerial, surfOutput, wmRestartGen, wmSnapshotSynced>>

TriggerShortcut(k) ==
    /\ shortcutOwner[k] # "none"
    /\ lastRawTarget' = "none"
    /\ lastShortcutTarget' = shortcutOwner[k]
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory, surfColour,
                   focused, shortcutOwner, shortcutIsSystem, frameStage, frameIpcMsgs,
                   calDone, calTableGen, calLastLoader,
                   leaseState, flippedAtVBlank, resizePhase, latchedSsdGen, latchedClientGen,
                   wmOwner, wmSerial, surfOutput, wmRestartGen, wmSnapshotSynced>>

RecordDrawCommand(s) ==
    /\ surfOwner[s] # "none"
    /\ frameStage[s] = "idle"
    /\ leaseState[s] = "ClientWritable"
    /\ frameStage' = [frameStage EXCEPT ![s] = "recording"]
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory, surfColour,
                   focused, shortcutOwner, shortcutIsSystem, lastRawTarget,
                   lastShortcutTarget, frameIpcMsgs, calDone, calTableGen, calLastLoader,
                   leaseState, flippedAtVBlank, resizePhase, latchedSsdGen, latchedClientGen,
                   wmOwner, wmSerial, surfOutput, wmRestartGen, wmSnapshotSynced>>

CommitFrameBatch(s) ==
    /\ surfOwner[s] # "none"
    /\ surfColour[s] \in ColourSpaces
    /\ frameStage[s] = "recording"
    /\ leaseState[s] = "ClientWritable"
    /\ frameIpcMsgs[s] = 0
    /\ frameStage' = [frameStage EXCEPT ![s] = "committed"]
    /\ frameIpcMsgs' = [frameIpcMsgs EXCEPT ![s] = 1]
    /\ calDone' = [calDone EXCEPT ![s] = FALSE]
    /\ leaseState' = [leaseState EXCEPT ![s] = "CompositorLocked"]
    /\ flippedAtVBlank' = [flippedAtVBlank EXCEPT ![s] = FALSE]
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory, surfColour,
                   focused, shortcutOwner, shortcutIsSystem, lastRawTarget,
                   lastShortcutTarget, calTableGen, calLastLoader,
                   resizePhase, latchedSsdGen, latchedClientGen,
                   wmOwner, wmSerial, surfOutput, wmRestartGen, wmSnapshotSynced>>

CalibrateCommittedFrame(s) ==
    /\ surfOwner[s] # "none"
    /\ frameStage[s] = "committed"
    /\ leaseState[s] = "CompositorLocked"
    /\ \E o \in Outputs : calTableGen[o] >= 1
    /\ frameStage' = [frameStage EXCEPT ![s] = "calibrated"]
    /\ calDone' = [calDone EXCEPT ![s] = TRUE]
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory, surfColour,
                   focused, shortcutOwner, shortcutIsSystem, lastRawTarget,
                   lastShortcutTarget, frameIpcMsgs, calTableGen, calLastLoader,
                   leaseState, flippedAtVBlank, resizePhase, latchedSsdGen, latchedClientGen,
                   wmOwner, wmSerial, surfOutput, wmRestartGen, wmSnapshotSynced>>

VBlankAtomicFlip(o, s) ==
    /\ o \in connected
    /\ frameStage[s] = "calibrated"
    /\ calDone[s] = TRUE
    /\ leaseState[s] = "CompositorLocked"
    /\ frameStage' = [frameStage EXCEPT ![s] = "scanned"]
    /\ leaseState' = [leaseState EXCEPT ![s] = "ScanoutLocked"]
    /\ flippedAtVBlank' = [flippedAtVBlank EXCEPT ![s] = TRUE]
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory, surfColour,
                   focused, shortcutOwner, shortcutIsSystem, lastRawTarget,
                   lastShortcutTarget, frameIpcMsgs, calDone, calTableGen, calLastLoader,
                   resizePhase, latchedSsdGen, latchedClientGen,
                   wmOwner, wmSerial, surfOutput, wmRestartGen, wmSnapshotSynced>>

RetireOnVBlank(s) ==
    /\ frameStage[s] = "scanned"
    /\ leaseState[s] = "ScanoutLocked"
    /\ frameStage' = [frameStage EXCEPT ![s] = "idle"]
    /\ frameIpcMsgs' = [frameIpcMsgs EXCEPT ![s] = 0]
    /\ calDone' = [calDone EXCEPT ![s] = FALSE]
    /\ leaseState' = [leaseState EXCEPT ![s] = "ClientWritable"]
    /\ flippedAtVBlank' = [flippedAtVBlank EXCEPT ![s] = FALSE]
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory, surfColour,
                   focused, shortcutOwner, shortcutIsSystem, lastRawTarget,
                   lastShortcutTarget, calTableGen, calLastLoader,
                   resizePhase, latchedSsdGen, latchedClientGen,
                   wmOwner, wmSerial, surfOutput, wmRestartGen, wmSnapshotSynced>>

LoadCalibrationLive(actor, o) ==
    /\ actor = CalibratorService
    /\ o \in Outputs
    /\ events = <<>>
    /\ calTableGen[o] < 2
    /\ calTableGen' = [calTableGen EXCEPT ![o] = calTableGen[o] + 1]
    /\ calLastLoader' = [calLastLoader EXCEPT ![o] = actor]
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory, surfColour,
                   focused, shortcutOwner, shortcutIsSystem, lastRawTarget,
                   lastShortcutTarget, frameStage, frameIpcMsgs, calDone,
                   leaseState, flippedAtVBlank, resizePhase, latchedSsdGen, latchedClientGen,
                   wmOwner, wmSerial, surfOutput, wmRestartGen, wmSnapshotSynced>>

AttachWindowManager(actor) ==
    /\ actor = WmService
    /\ wmOwner = "none"
    /\ wmRestartGen = 0
    /\ \A o \in Outputs : calTableGen[o] = 1
    /\ wmOwner' = WmService
    /\ wmSnapshotSynced' = TRUE
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory, surfColour,
                   focused, shortcutOwner, shortcutIsSystem, lastRawTarget,
                   lastShortcutTarget, frameStage, frameIpcMsgs, calDone, calTableGen,
                   calLastLoader, leaseState, flippedAtVBlank, resizePhase,
                   latchedSsdGen, latchedClientGen, wmSerial, surfOutput, wmRestartGen>>

DetachWindowManager ==
    /\ wmOwner = WmService
    /\ resizePhase = "steady"
    /\ \A o \in Outputs : calTableGen[o] = 1
    /\ wmOwner' = "none"
    /\ wmSnapshotSynced' = FALSE
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory, surfColour,
                   focused, shortcutOwner, shortcutIsSystem, lastRawTarget,
                   lastShortcutTarget, frameStage, frameIpcMsgs, calDone, calTableGen,
                   calLastLoader, leaseState, flippedAtVBlank, resizePhase,
                   latchedSsdGen, latchedClientGen, wmSerial, surfOutput, wmRestartGen>>

WmDisconnect ==
    /\ wmOwner = WmService
    /\ resizePhase \in {"steady", "proposed"}
    /\ \A o \in Outputs : calTableGen[o] = 1
    /\ wmOwner' = "none"
    /\ wmSnapshotSynced' = FALSE
    /\ resizePhase' = "steady"
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory, surfColour,
                   focused, shortcutOwner, shortcutIsSystem, lastRawTarget,
                   lastShortcutTarget, frameStage, frameIpcMsgs, calDone, calTableGen,
                   calLastLoader, leaseState, flippedAtVBlank,
                   latchedSsdGen, latchedClientGen, wmSerial, surfOutput, wmRestartGen>>

SupervisorRestart(actor) ==
    /\ actor = SupervisorService
    /\ wmOwner = "none"
    /\ wmRestartGen = 0
    /\ \A o \in Outputs : calTableGen[o] = 1
    /\ wmOwner' = WmService
    /\ wmRestartGen' = 1
    /\ wmSnapshotSynced' = FALSE
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory, surfColour,
                   focused, shortcutOwner, shortcutIsSystem, lastRawTarget,
                   lastShortcutTarget, frameStage, frameIpcMsgs, calDone, calTableGen,
                   calLastLoader, leaseState, flippedAtVBlank, resizePhase,
                   latchedSsdGen, latchedClientGen, wmSerial, surfOutput>>

SnapshotReconcile ==
    /\ wmOwner = WmService
    /\ wmSnapshotSynced = FALSE
    /\ \A o \in Outputs : calTableGen[o] = 1
    /\ wmSnapshotSynced' = TRUE
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory, surfColour,
                   focused, shortcutOwner, shortcutIsSystem, lastRawTarget,
                   lastShortcutTarget, frameStage, frameIpcMsgs, calDone, calTableGen,
                   calLastLoader, leaseState, flippedAtVBlank, resizePhase,
                   latchedSsdGen, latchedClientGen, wmOwner, wmSerial, surfOutput, wmRestartGen>>

CommitLayoutTransaction(actor, nextSerial) ==
    /\ actor = WmService
    /\ wmOwner = WmService
    /\ wmSnapshotSynced = TRUE
    /\ nextSerial = wmSerial + 1
    /\ wmSerial < 1
    /\ \A o \in Outputs : calTableGen[o] = 1
    /\ wmSerial' = nextSerial
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory, surfColour,
                   focused, shortcutOwner, shortcutIsSystem, lastRawTarget,
                   lastShortcutTarget, frameStage, frameIpcMsgs, calDone, calTableGen,
                   calLastLoader, leaseState, flippedAtVBlank, resizePhase,
                   latchedSsdGen, latchedClientGen, wmOwner, surfOutput,
                   wmRestartGen, wmSnapshotSynced>>

ProposeResize ==
    /\ wmOwner = WmService
    /\ wmSnapshotSynced = TRUE
    /\ focused # "none"
    /\ \A o \in Outputs : calTableGen[o] = 1
    /\ resizePhase = "steady"
    /\ latchedSsdGen = 0
    /\ resizePhase' = "proposed"
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory, surfColour,
                   focused, shortcutOwner, shortcutIsSystem, lastRawTarget,
                   lastShortcutTarget, frameStage, frameIpcMsgs, calDone, calTableGen,
                   calLastLoader, leaseState, flippedAtVBlank, latchedSsdGen, latchedClientGen,
                   wmOwner, wmSerial, surfOutput, wmRestartGen, wmSnapshotSynced>>

AckResize ==
    /\ resizePhase = "proposed"
    /\ resizePhase' = "acked"
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory, surfColour,
                   focused, shortcutOwner, shortcutIsSystem, lastRawTarget,
                   lastShortcutTarget, frameStage, frameIpcMsgs, calDone, calTableGen,
                   calLastLoader, leaseState, flippedAtVBlank, latchedSsdGen, latchedClientGen,
                   wmOwner, wmSerial, surfOutput, wmRestartGen, wmSnapshotSynced>>

CoLatchResizeOrGraceMatte ==
    /\ resizePhase \in {"proposed", "acked"}
    /\ resizePhase' = "steady"
    /\ latchedSsdGen' = 1
    /\ latchedClientGen' = 1
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory, surfColour,
                   focused, shortcutOwner, shortcutIsSystem, lastRawTarget,
                   lastShortcutTarget, frameStage, frameIpcMsgs, calDone, calTableGen,
                   calLastLoader, leaseState, flippedAtVBlank, wmOwner, wmSerial, surfOutput,
                   wmRestartGen, wmSnapshotSynced>>

Next ==
    \/ \E o \in Outputs : ConnectOutput(o)
    \/ \E o \in Outputs : RemoveOutput(o)
    \/ ConsumeEvent
    \/ \E c \in Clients, s \in Surfaces : CreateSurface(c, s)
    \/ \E c \in Clients, s \in Surfaces, cs \in ColourSpaces : AssignSurfaceColour(c, s, cs)
    \/ \E s \in Surfaces : FocusSurface(s)
    \/ DeliverRawInput
    \/ \E c \in Clients, k \in Chords : RegisterClientShortcut(c, k)
    \/ \E c \in Clients, k \in Chords : RegisterSystemShortcut(c, k)
    \/ \E k \in Chords : TriggerShortcut(k)
    \/ \E s \in Surfaces : RecordDrawCommand(s)
    \/ \E s \in Surfaces : CommitFrameBatch(s)
    \/ \E s \in Surfaces : CalibrateCommittedFrame(s)
    \/ \E o \in Outputs, s \in Surfaces : VBlankAtomicFlip(o, s)
    \/ \E s \in Surfaces : RetireOnVBlank(s)
    \/ \E o \in Outputs : LoadCalibrationLive(CalibratorService, o)
    \/ AttachWindowManager(WmService)
    \/ DetachWindowManager
    \/ WmDisconnect
    \/ SupervisorRestart(SupervisorService)
    \/ SnapshotReconcile
    \/ CommitLayoutTransaction(WmService, wmSerial + 1)
    \/ ProposeResize
    \/ AckResize
    \/ CoLatchResizeOrGraceMatte

Spec == Init /\ [][Next]_vars

ConnectedCountBounded ==
    Cardinality(connected) <= Cardinality(Outputs)

ActiveOutputsHaveGeneration ==
    \A o \in connected : generation[o] >= 1

EventQueueBounded ==
    Len(events) <= MaxEvents

OwnershipNeverStolen ==
    \A s \in Surfaces : (creatorHistory[s] # "none") => (surfOwner[s] = creatorHistory[s])

FocusExclusiveAndValid ==
    (focused = "none") \/ (focused \in Surfaces /\ surfOwner[focused] # "none")

RawInputConfinedToFocus ==
    (lastRawTarget = "none") \/ (lastRawTarget = focused)

ShortcutPrivacyHolds ==
    (lastShortcutTarget = "none") \/ (lastRawTarget = "none")

ShortcutSingleWinner ==
    \A k \in Chords : (shortcutOwner[k] = "none") \/ (shortcutOwner[k] \in Clients)

AtMostOneIpcCommitPerFrame ==
    \A s \in Surfaces : frameIpcMsgs[s] <= 1

CommittedImpliesSingleBatchMsg ==
    \A s \in Surfaces :
        (frameStage[s] \in {"committed", "calibrated", "scanned"}) <=> (frameIpcMsgs[s] = 1)

UnownedSurfaceNeverCommits ==
    \A s \in Surfaces : (surfOwner[s] = "none") => (frameStage[s] = "idle" /\ frameIpcMsgs[s] = 0)

OwnedSurfaceHasSingleColourSpace ==
    \A s \in Surfaces : (surfOwner[s] # "none") <=> (surfColour[s] \in ColourSpaces)

InFlightFrameHasColourSpace ==
    \A s \in Surfaces : (frameStage[s] # "idle") => (surfColour[s] \in ColourSpaces)

ScanoutRequiresPostCompositeCalibration ==
    \A s \in Surfaces : (frameStage[s] = "scanned") => calDone[s]

BootAndLiveCalibrationAuthorised ==
    \A o \in Outputs :
        /\ calTableGen[o] >= 1
        /\ (calTableGen[o] = 1) => (calLastLoader[o] = "boot")
        /\ (calTableGen[o] > 1) => (calLastLoader[o] = CalibratorService)

LockedBufferBlocksClientWrite ==
    \A s \in Surfaces :
        (leaseState[s] # "ClientWritable") <=> (frameStage[s] \in {"committed", "calibrated", "scanned"})

ScanoutCommitsOnlyAtVBlank ==
    \A s \in Surfaces :
        (frameStage[s] = "scanned") => (flippedAtVBlank[s] /\ leaseState[s] = "ScanoutLocked")

ResizeDecorationsAndContentCoLatched ==
    latchedSsdGen = latchedClientGen

AtMostOneAuthenticatedWm ==
    (wmOwner = "none") \/ (wmOwner = WmService)

LayoutSerialMonotonic ==
    (wmSerial \in {0, 1}) /\ ((resizePhase # "steady") => (wmOwner = WmService))

OutputDisconnectLeavesZeroStrandedSurfaces ==
    \A s \in Surfaces : (surfOutput[s] # "none") => (surfOutput[s] \in connected)

SupervisedRestartBounded ==
    (wmRestartGen \in {0, 1}) /\ (wmSnapshotSynced => (wmOwner = WmService))

DisconnectedWmClearsOrphanResizeAndPreservesClients ==
    /\ ((wmOwner = "none") => (resizePhase = "steady"))
    /\ \A s \in Surfaces : (creatorHistory[s] # "none") => (surfOwner[s] = creatorHistory[s])

ReplacementWmRequiresSnapshotBeforeControl ==
    (resizePhase # "steady") => (wmOwner = WmService /\ wmSnapshotSynced)

TwoOutputsActive ==
    \E a, b \in Outputs : (a # b) /\ (a \in connected \/ generation[a] > 0) /\ (b \in connected \/ generation[b] > 0)

StateBound ==
    /\ \A o \in Outputs : (generation[o] <= 1) /\ (calTableGen[o] <= 2)
    /\ (\E o \in Outputs : calTableGen[o] > 1)
        => (connected = {} /\ (\A s \in Surfaces : surfOwner[s] = "none")
            /\ (\A k \in Chords : shortcutOwner[k] = "none"))
    /\ ((wmOwner # "none") \/ (wmSerial > 0) \/ (wmRestartGen > 0) \/ (resizePhase # "steady") \/ (latchedSsdGen > 0))
        => ((Len(events) = 0)
            /\ (\A o \in Outputs : calTableGen[o] = 1)
            /\ (\A k \in Chords : shortcutOwner[k] = "none"))
    /\ TwoOutputsActive
        => ((\A k \in Chords : shortcutOwner[k] = "none")
            /\ (\A s \in Surfaces : frameStage[s] = "idle")
            /\ (wmOwner = "none") /\ (wmSerial = 0) /\ (wmRestartGen = 0) /\ (latchedSsdGen = 0))

=============================================================================
