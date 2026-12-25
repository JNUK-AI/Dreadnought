---------------------------- MODULE DisplayProtocol ----------------------------
\* Abstract state machine for Dreadnought Phase 001 OutputRegistry hotplug topology
\* and Phase 002 client isolation, exclusive focus, and brokered global shortcuts.

EXTENDS FiniteSets, Naturals, Sequences

CONSTANTS Outputs, MaxEvents, Clients, Surfaces, Chords

VARIABLES
    connected,          \* Subset of currently connected display outputs
    generation,         \* Monotonic connection generation per output
    events,             \* Bounded FIFO sequence of [output, kind, gen] topology events
    surfOwner,          \* Active owner client per surface, or "none"
    creatorHistory,     \* First-ever creator client per surface, or "none"
    focused,            \* Single focused surface, or "none"
    shortcutOwner,      \* Active winning registrant per chord, or "none"
    shortcutIsSystem,   \* True when winning chord belongs to the window manager
    lastRawTarget,      \* Last surface receiving a raw input event, or "none"
    lastShortcutTarget  \* Last client receiving a shortcut activation, or "none"

vars == <<connected, generation, events, surfOwner, creatorHistory,
          focused, shortcutOwner, shortcutIsSystem, lastRawTarget, lastShortcutTarget>>

EventKinds == {"connected", "removed"}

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
    /\ focused \in Surfaces \cup {"none"}
    /\ shortcutOwner \in [Chords -> Clients \cup {"none"}]
    /\ shortcutIsSystem \in [Chords -> BOOLEAN]
    /\ lastRawTarget \in Surfaces \cup {"none"}
    /\ lastShortcutTarget \in Clients \cup {"none"}

Init ==
    /\ connected = {}
    /\ generation = [o \in Outputs |-> 0]
    /\ events = <<>>
    /\ surfOwner = [s \in Surfaces |-> "none"]
    /\ creatorHistory = [s \in Surfaces |-> "none"]
    /\ focused = "none"
    /\ shortcutOwner = [k \in Chords |-> "none"]
    /\ shortcutIsSystem = [k \in Chords |-> FALSE]
    /\ lastRawTarget = "none"
    /\ lastShortcutTarget = "none"

ConnectOutput(o) ==
    /\ o \in Outputs
    /\ o \notin connected
    /\ Len(events) < MaxEvents
    /\ LET nextGen == generation[o] + 1
       IN /\ connected' = connected \cup {o}
          /\ generation' = [generation EXCEPT ![o] = nextGen]
          /\ events' = Append(events, [output |-> o, kind |-> "connected", gen |-> nextGen])
    /\ UNCHANGED <<surfOwner, creatorHistory, focused, shortcutOwner, shortcutIsSystem,
                   lastRawTarget, lastShortcutTarget>>

RemoveOutput(o) ==
    /\ o \in connected
    /\ Len(events) < MaxEvents
    /\ connected' = connected \ {o}
    /\ generation' = generation
    /\ events' = Append(events, [output |-> o, kind |-> "removed", gen |-> generation[o]])
    /\ UNCHANGED <<surfOwner, creatorHistory, focused, shortcutOwner, shortcutIsSystem,
                   lastRawTarget, lastShortcutTarget>>

ConsumeEvent ==
    /\ Len(events) > 0
    /\ events' = Tail(events)
    /\ UNCHANGED <<connected, generation, surfOwner, creatorHistory, focused,
                   shortcutOwner, shortcutIsSystem, lastRawTarget, lastShortcutTarget>>

CreateSurface(c, s) ==
    /\ surfOwner[s] = "none"
    /\ creatorHistory[s] = "none"
    /\ surfOwner' = [surfOwner EXCEPT ![s] = c]
    /\ creatorHistory' = [creatorHistory EXCEPT ![s] = c]
    /\ UNCHANGED <<connected, generation, events, focused, shortcutOwner, shortcutIsSystem,
                   lastRawTarget, lastShortcutTarget>>

FocusSurface(s) ==
    /\ surfOwner[s] # "none"
    /\ focused' = s
    /\ lastRawTarget' = "none"
    /\ lastShortcutTarget' = "none"
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory,
                   shortcutOwner, shortcutIsSystem>>

DeliverRawInput ==
    /\ focused # "none"
    /\ lastRawTarget' = focused
    /\ lastShortcutTarget' = "none"
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory,
                   focused, shortcutOwner, shortcutIsSystem>>

RegisterClientShortcut(c, k) ==
    /\ shortcutOwner[k] = "none"
    /\ shortcutOwner' = [shortcutOwner EXCEPT ![k] = c]
    /\ shortcutIsSystem' = [shortcutIsSystem EXCEPT ![k] = FALSE]
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory,
                   focused, lastRawTarget, lastShortcutTarget>>

RegisterSystemShortcut(c, k) ==
    /\ (shortcutOwner[k] = "none") \/ (~shortcutIsSystem[k])
    /\ shortcutOwner' = [shortcutOwner EXCEPT ![k] = c]
    /\ shortcutIsSystem' = [shortcutIsSystem EXCEPT ![k] = TRUE]
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory,
                   focused, lastRawTarget, lastShortcutTarget>>

TriggerShortcut(k) ==
    /\ shortcutOwner[k] # "none"
    /\ lastRawTarget' = "none"
    /\ lastShortcutTarget' = shortcutOwner[k]
    /\ UNCHANGED <<connected, generation, events, surfOwner, creatorHistory,
                   focused, shortcutOwner, shortcutIsSystem>>

\* Mutant action retained commented for non-vacuity reference:
\* StealSurface(c, s) == surfOwner[s] # "none" /\ surfOwner[s] # c /\ surfOwner' = [surfOwner EXCEPT ![s] = c]

Next ==
    \/ \E o \in Outputs : ConnectOutput(o)
    \/ \E o \in Outputs : RemoveOutput(o)
    \/ ConsumeEvent
    \/ \E c \in Clients, s \in Surfaces : CreateSurface(c, s)
    \/ \E s \in Surfaces : FocusSurface(s)
    \/ DeliverRawInput
    \/ \E c \in Clients, k \in Chords : RegisterClientShortcut(c, k)
    \/ \E c \in Clients, k \in Chords : RegisterSystemShortcut(c, k)
    \/ \E k \in Chords : TriggerShortcut(k)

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

StateBound ==
    \A o \in Outputs : generation[o] <= 1

=============================================================================
