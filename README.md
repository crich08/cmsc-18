# VITAL Complete Blood Count Evaluation

VITAL records vital signs and evaluates ten CBC results for one patient at a time. It displays each entered result as Low, Normal, or High and shows its reference interval. The Critical condition label is used only for the final CBC evaluation.

## Build and run

From this directory in PowerShell:

```powershell
gcc -std=c99 -Wall -Wextra -Wpedantic -O2 vitals.c -o vitals.exe
.\vitals.exe
```

On Linux or macOS, build with `gcc -std=c99 -Wall -Wextra -Wpedantic -O2 vitals.c -o vitals` and run `./vitals`.

Each menu opens as a full-screen BIOS-style screen with a centered title bar and centered options: move with the **Up/Down arrow keys** and press **Enter** to choose. Names, dates, and measurements are still typed. Start by selecting **Register a patient and enter measurements**. VITAL assigns the first available ID starting at `P001`. Enter the patient name, birthday (YYYY-MM-DD), and the male or female reference setting used by the lab. Choose CBC results, vital signs, or both, then enter the visit date. Older profiles prompt for the new information when opened. If the reference setting is unknown, the program displays the readings without scoring them. Press Enter to skip any unavailable result. The evaluation appears after the results are saved. To update an existing visit, use its original date and visit type. For WBC and platelets, enter the value in thousands per microliter. For example, enter `7.5` for a WBC count of 7,500/uL.

## Normal reference intervals

VITAL uses Mayo Clinic Laboratories reference intervals for the selected sex and the patient's age on the CBC date. Infant intervals use days or completed months. Older intervals use year bands. A result below its interval is Low, one within it (including both endpoints) is Normal, and one above it is High.

| Test | Unit | Adult male interval | Adult female interval |
| --- | --- | --- | --- |
| Red blood cell count | 10^6/uL | 4.35?5.65 | 3.92?5.13 |
| White blood cell count | 10^3/uL | 3.4?9.6 | 3.4?9.6 |
| Hemoglobin | g/dL | 13.2?16.6 | 11.6?15.0 |
| Hematocrit | % | 38.3?48.6 | 35.5?44.9 |
| Platelet count | 10^3/uL | 135?317 | 157?371 |

[Mayo Clinic Laboratories CBC reference intervals](https://mml.testcatalog.org/show/CBC#ReferenceValues)

MCV, MCH, MCHC, RDW, and MPV use the [Michigan Medicine MLabs CBC intervals](https://mlabs.umich.edu/tests/complete-blood-count-cbc). Each added index has weight 1 and contributes to the CBC score when entered.

Vital signs include pulse, systolic and diastolic blood pressure, oxygen saturation, temperature in Celsius, and respiratory rate. The dashboard classifies adult readings using resting adult ranges and shows pediatric readings as recorded. The CBC score uses CBC values only. [MedlinePlus vital signs](https://medlineplus.gov/ency/article/002341.htm) ? [MedlinePlus pulse oximetry](https://medlineplus.gov/lab-tests/pulse-oximetry/)

## How the evaluation works

The program uses the latest dated CBC, preferring a follow-up when visits have the same date. It assigns 0 to a Normal result and 1 to a Low or High result. WBC, hemoglobin, and platelets have weight 2. All other CBC results have weight 1. Divide the total weight of results outside range by the total weight of entered results.

| Final CBC evaluation | Project rule |
| --- | --- |
| Absolutely healthy | All ten results are present and within range |
| Relatively fine | All ten results are present and more than 0% but less than 50% of the weighted results are outside range |
| Critical condition | All ten results are present and at least 50% of the weighted results are outside range |
| Incomplete CBC | At least one result is entered and at least one is missing |

The weights and 50% threshold are assignment scoring choices. The labels summarize these CBC results. Actual clinical assessment requires more information.

Profiles and results are saved in `vitals_data.tsv`. Older files can still be opened. Older records retain their saved values. Any CBC indices that were previously unavailable appear as not entered.
