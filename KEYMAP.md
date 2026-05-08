# Scientific Calculator Key Matrix

This project uses three 4x4 matrix keypads as one 4x12 keypad matrix.

## Hardware Layout

The three physical keypads are arranged left to right:

```text
[Keypad 1: control/navigation] [Keypad 2: main input] [Keypad 3: science/functions]
```

The four row lines are shared by all three keypads. Each keypad keeps its own
four column lines.

```text
R1-R4  -> shared across all three keypads
C01-C04 -> keypad 1 columns
C05-C08 -> keypad 2 columns
C09-C12 -> keypad 3 columns
```

Suggested TCA9555 mapping:

```text
P00 -> R1
P01 -> R2
P02 -> R3
P03 -> R4

P04 -> C01
P05 -> C02
P06 -> C03
P07 -> C04

P10 -> C05
P11 -> C06
P12 -> C07
P13 -> C08

P14 -> C09
P15 -> C10
P16 -> C11
P17 -> C12
```

## Key Layout

```text
Row/Col | C01    C02    C03     C04   || C05 C06 C07 C08 || C09  C10  C11   C12
--------|------------------------------||-----------------||---------------------
R1      | SHIFT  UP     MODE    PGUP   || 7   8   9   /   || sin  cos  tan   DRG
R2      | LEFT   OK     RIGHT   VAR    || 4   5   6   *   || log  ln   sqrt  ^
R3      | EXACT  DOWN   SET     KEYMAP || 1   2   3   -   || x2   inv  n!    EXP
R4      | CTRL   BACK   ANS     PGDN   || 0   .   =   +   || (    )    pi    e
```

## Key Groups

### Keypad 1: Control and Navigation

```text
SHIFT  UP     MODE    PGUP
LEFT   OK     RIGHT   VAR
EXACT  DOWN   SET     KEYMAP
CTRL   BACK   ANS     PGDN
```

- `SHIFT`: secondary function modifier.
- `CTRL`: system/action modifier.
- `OK`: confirm/select.
- `UP`, `DOWN`, `LEFT`, `RIGHT`: cursor and menu navigation.
- `PGUP`, `PGDN`: history/menu page navigation.
- `MODE`: calculator mode selection.
- `SET`: settings.
- `EXACT`: toggle exact expression / decimal approximation display.
- `VAR`: variable list/view.
- `KEYMAP`: show key mapping/help.
- `BACK`: back/cancel.
- `ANS`: previous answer.

### Keypad 2: Main Input

```text
7  8  9  /
4  5  6  *
1  2  3  -
0  .  =  +
```

This is the primary input area for numbers and basic arithmetic.

### Keypad 3: Scientific Functions

```text
sin  cos  tan   DRG
log  ln   sqrt  ^
x2   inv  n!    EXP
(    )    pi    e
```

- `DRG`: angle mode toggle, initially `DEG` / `RAD`.
- `sqrt`: square root.
- `^`: power operator.
- `x2`: square.
- `inv`: reciprocal, `x^-1`.
- `n!`: factorial.
- `EXP`: scientific notation exponent entry.
- `pi`, `e`: constants.

## Possible Shift Functions

These are reserved for later firmware work:

```text
SHIFT + sin  -> asin
SHIFT + cos  -> acos
SHIFT + tan  -> atan
SHIFT + log  -> 10^x
SHIFT + ln   -> e^x
SHIFT + x2   -> sqrt, if a physical sqrt key is repurposed later
```

## Scan Notes

Recommended scan behavior:

1. Configure `R1-R4` as outputs.
2. Configure `C01-C12` as inputs with pull-ups.
3. Drive all rows high.
4. Drive one row low at a time.
5. Read all twelve columns.
6. A low column means the key at the active row and that column is pressed.

For perfboard wiring, use four horizontal row buses and route the twelve
columns individually back to the TCA9555.
