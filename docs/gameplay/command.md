# Missions, rules and the computer

What your units may do by themselves, and how the computer plays.

[All pages of the player's handbook](README.md)

## Missions and rules of engagement

**Doctrine/ROE** has one window with two pages:

- **Missions** (Ctrl+D) are what your side is trying to do. Each has a name, a doctrine such as Anti-submarine patrol, Blockade a port or Attack shipping, an area and its units. Units without a mission follow the side's own doctrine. **New Mission** adds one; tick its units, choose the doctrine, pick the points on the map, then **Order Changes**. You can also right-click a unit and use **Mission**. **Define** shows how each one works and lets you make your own: whom to look at first, whether to attack, shadow or ignore enemies, distances, speeds, and the rules of engagement that come with it. Your own are kept on this computer and travel inside the scenarios that use them. The computer follows missions whenever it commands your side; while you command, ships wait for your orders, but the rules, radar and sonar settings of their mission count. See [GR-038](../../rules/GR-038-doctrine-and-scenario-tools.md).
- **Rules of Engagement** (Ctrl+R) is whom automatic weapons may fire at, how units defend themselves, how many rounds they use, whether radar and active sonar are on, and when a damaged ship withdraws. Pick the whole side, a mission or a unit. Each setting is looked up in the unit first, then in its mission, then in the side, and the window says where it comes from; **Own** marks one set right there ([GR-044](../../rules/GR-044-missions-and-inheritance.md)). Start with a preset for the whole side and change only what differs. **Weapons Release Authorization (WRA)** is Hold, Tight or Free, for aircraft, ships and submarines each. On Hold, units fire only on your order, or in return. Tight, which most games start with, fires only at contacts marked HOSTILE; Free fires at anything not marked FRIENDLY or NEUTRAL, so mark neutral ships first. **Missile defense** has the same three words: Hold does nothing against missiles, Tight shoots at those that come at you, Free at every one in reach. It is a setting of its own: with WRA on Hold your ships still shoot missiles down. The same settings are on the unit card. See [GR-029](../../rules/GR-029-doctrine.md).

## Radio

Units report what they see by radio, every three minutes unless you change it ([GR-082](../../rules/GR-082-communications.md)). Each report can be heard, and gives the enemy a bearing ([GR-124](../../rules/GR-124-radio-war.md)). To stay hidden, set **Radio** to Passive as well as Radar. A jamming aircraft near by can also drown what your ships hear: the unit's page then says so. In some scenarios your orders wait until a unit that is cut off hears you again; bring a submarine up to raise its mast.

## Play styles

Each side has a **play style**: the rules of engagement it starts with, so that you do not have to set up anything first. It is for your units as well as for the computer's.

| Style | In short |
|---|---|
| **Normal** | Fights known enemies, looks around with its radar now and then, and tells the truth about itself |
| **Sneaky** | Radar and radio quiet, hides among merchants, says it is a civilian until somebody has fired, and fires from closer by |
| **Bold** | Radar on, straight at the enemy, fires early and twice as much, and withdraws late |
| **Conservative** | Fires only when sure, keeps weapons back, says nothing about itself, and withdraws early |

The scenario sets the style of each side. Whoever starts the game can choose another one below the sides in the start window, or in **Load Scenario**. Everybody sees it, in the **Players** panel, the briefing and the log. After that, change single rules with Ctrl+R; the other side is not told. What a scenario orders a mission or a unit still counts more. All the values are in [GR-104](../../rules/GR-104-play-styles.md).

## Playing against the computer

Join as BLUE or RED, and after 20 seconds the computer commands the other side if nobody else has joined it. When a player joins that side, the computer hands over at once and puts its rules of engagement back as they were. If a player drops out, it takes over after the same 20 seconds. Join as NEUTRAL to watch the computer play both sides. Start the server with `--computer=off` to leave empty sides without a commander.

**It attacks your bases** when it has bombers or missiles for land, and shells them with its ships ([GR-125](../../rules/GR-125-computer-attacks-bases.md)). Its strikes come with fighters as escort, take a tanker if the way is long, and its carriers keep a patrol up ([GR-126](../../rules/GR-126-escorts-patrols-tankers.md)). A single scout near a carrier will be met. Give your bases air defences and fighters. It does not know what is left of a base either: it counts what it has sent. A *Sneaky* or *Conservative* side uses only missiles from far away. The rule is **Computer attacks bases** in the rules of engagement; on *Never* it leaves them alone. The same rule counts for ships that you hand over to the computer.

The computer sees only what a player on its side would see, and in the supplied scenarios fires only at ships it has positively identified or that have attacked it.

Your own ships defend themselves: when attacked they switch on their radars, shoot down missiles and return fire at contacts known to be hostile, even on Hold. Ships and submarines also turn away from torpedoes, aircraft from missiles, and damaged ships and submarines withdraw ([GR-048](../../rules/GR-048-evading-and-withdrawing.md)). The log tells you when. Order a new course to take the helm back. Change this with **Evade when attacked**, **Return fire** and **Radar on when attacked** in the rules of engagement.

Rules of engagement also decide what the computer may do. In the default scenario both sides fire by themselves at ships they know to be hostile. **As BLUE, your two frigates open fire after about 6 minutes.** To give every order to fire yourself, press Ctrl+R first and choose the preset **Self-defense only** for the whole side.

In the default scenario the computer's helicopter does most of the identifying, so shooting it down or keeping it away buys you time. See [GR-030](../../rules/GR-030-computer-opponent.md).

As NEUTRAL you can attack either side. The side you attack marks your ship hostile once it has worked out who fired, and fires back; the other side still sees a neutral. Your ships must be armed for that: the merchants of the default scenario are not.
