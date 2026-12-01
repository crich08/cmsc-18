# VITAL C terminal edition

This is a standalone C terminal edition of the VITAL workflows. It lives alongside the browser application in this folder; it does not replace or modify the existing HTML/JavaScript app.

## Features

- Simulated crew-badge registration and sign-in; badge serials are typed locally, not read from NFC hardware.
- Load the supplied static AST-001 baseline/flight dataset from `demo_records.csv`.
- Run a sample-analysis progress simulation that displays existing blood results without inventing readings.
- Record dated baseline or flight vital-sign, blood-analysis, and radiation measurements; unknown values may be left blank.
- Import measurement rows from CSV, view the latest dashboard, measurement history, and baseline-to-flight differences.
- Review configured-range alerts and persist local acknowledgements.
- Maintain a local follow-up checklist and use the offline, rules-based Orbi assistant.
- View a local roster/coverage summary. This is not a protected admin dashboard.
- Persist profiles, measurements, acknowledgements, and checklist state in `vitals_data.tsv` in the current working directory.
- Keep physical radiation dose and biological response metrics distinct.

The reference ranges mirror the values documented in the parent [VITAL README](../README.md). TNF-alpha is intentionally marked not rated because that source does not configure a reference range. These prototype ranges are not clinically validated.

## Build and run

From this directory with GCC or MinGW. Run the program from this directory if you want to load the included demo snapshot:

```sh
gcc -std=c99 -Wall -Wextra -Wpedantic -O2 vitals.c -o vitals
./vitals
```

On Windows, run `vitals.exe` after compiling:

```powershell
gcc -std=c99 -Wall -Wextra -Wpedantic -O2 vitals.c -o vitals.exe
.\vitals.exe
```

The program has no third-party dependencies. Keep the executable and its data file in a location appropriate for the sensitivity of health information.

## Import CSV format

The importer accepts UTF-8/ASCII CSV with one measurement per row and this exact header:

```csv
astronaut_id,date,phase,section,metric,value
AST-001,2026-12-01,flight,vitals,heartRate,72
```

`phase` is `baseline` or `flight`; `section` is `vitals`, `blood`, or `radiation`; `metric` uses the IDs in `demo_records.csv`. Quoted fields and `.xlsx` files are not supported. The profile must already exist. Imports are validated before they are committed.

## Scope and limitations

This edition is a local terminal prototype, not a medical device or production system. It has no browser UI, actual NFC reader, hardware/sensor integration, XLSX import, protected administrator or astronaut authentication, database encryption, shared synchronization, backend API, or remote AI. The demo badge and roster view are not security controls. The offline assistant uses simple local rules and is not a clinician. Thresholds and radiation alerts are not clinically validated. Data-file access is not protected by application-level encryption; do not store real sensitive health data with this prototype.
