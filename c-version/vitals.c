#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_PROFILES 100
#define MAX_RECORDS 1000
#define TASK_COUNT 5
#define DATA_FILE "vitals_data.tsv"
#define METRIC_COUNT 34

enum Section {
    VITALS = 1,
    BLOOD = 2,
    RADIATION = 3
};

typedef struct {
    char id[32];
    char name[80];
    char mission[48];
    char card_id[48];
    unsigned char tasks_done[TASK_COUNT];
} Profile;

typedef struct {
    char astronaut_id[32];
    char date[11];
    int section;
    int baseline;
    double values[METRIC_COUNT];
    unsigned char present[METRIC_COUNT];
    unsigned char acknowledged[METRIC_COUNT];
} HealthRecord;

typedef struct {
    const char *name;
    const char *unit;
    int section;
    double min;
    double max;
    double warning_low;
    double warning_high;
    double critical_low;
    double critical_high;
} Metric;

#define NO_LIMIT NAN
static const Metric metrics[METRIC_COUNT] = {
    {"Heart Rate", "bpm", VITALS, 60, 100, 50, 110, 40, 130},
    {"Systolic Blood Pressure", "mmHg", VITALS, 90, 120, 85, 135, 75, 160},
    {"Diastolic Blood Pressure", "mmHg", VITALS, 60, 80, 55, 90, 45, 105},
    {"Oxygen Saturation", "%", VITALS, 95, 100, 92, NO_LIMIT, 88, NO_LIMIT},
    {"Body Temperature", "C", VITALS, 36.1, 37.2, 35.5, 37.8, 35, 39},
    {"Respiratory Rate", "breaths/min", VITALS, 12, 20, 10, 24, 8, 30},
    {"Heart Rate Variability", "ms", VITALS, 40, 100, 25, 120, 15, 150},
    {"Red Blood Cell Count", "10^6/uL", BLOOD, 4.3, 5.9, 3.8, 6.3, 3.2, 7},
    {"White Blood Cell Count", "10^3/uL", BLOOD, 4.5, 11, 3.5, 13, 2.5, 18},
    {"Hemoglobin", "g/dL", BLOOD, 13.8, 17.2, 12, 18, 10, 20},
    {"Hematocrit", "%", BLOOD, 40, 50, 36, 54, 30, 60},
    {"Platelet Count", "10^3/uL", BLOOD, 150, 450, 100, 500, 50, 700},
    {"Neutrophils", "%", BLOOD, 40, 70, 30, 75, 20, 85},
    {"Lymphocytes", "%", BLOOD, 20, 40, 15, 45, 10, 55},
    {"Monocytes", "%", BLOOD, 2, 8, 1, 11, 0.5, 15},
    {"Eosinophils", "%", BLOOD, 1, 4, 0.5, 6, 0, 10},
    {"Basophils", "%", BLOOD, 0.5, 1, 0.2, 2, 0, 4},
    {"Immature Granulocytes", "%", BLOOD, 0, 0.5, NO_LIMIT, 1.5, NO_LIMIT, 4},
    {"Erythroblasts", "%", BLOOD, 0, 0.1, NO_LIMIT, 0.5, NO_LIMIT, 2},
    {"C-Reactive Protein", "mg/L", BLOOD, 0, 3, NO_LIMIT, 3, NO_LIMIT, 10},
    {"Ferritin", "ng/mL", BLOOD, 30, 300, 15, 400, 10, 800},
    {"Interleukin-6", "pg/mL", BLOOD, 0, 5, NO_LIMIT, 5, NO_LIMIT, 15},
    {"Tumor Necrosis Factor Alpha", "pg/mL", BLOOD, NO_LIMIT, NO_LIMIT, NO_LIMIT, NO_LIMIT, NO_LIMIT, NO_LIMIT},
    {"Cortisol", "ug/dL", BLOOD, 6, 23, 4, 28, 2, 40},
    {"Troponin-I", "ng/mL", BLOOD, 0, 0.04, NO_LIMIT, 0.04, NO_LIMIT, 0.15},
    {"Sodium", "mEq/L", BLOOD, 135, 145, 130, 150, 125, 155},
    {"Potassium", "mEq/L", BLOOD, 3.5, 5, 3.2, 5.3, 2.8, 6},
    {"Daily Physical Exposure", "mSv/day", RADIATION, 0.5, 2, NO_LIMIT, 5, NO_LIMIT, 50},
    {"Cumulative Mission Dose", "mSv", RADIATION, 0, 200, NO_LIMIT, 300, NO_LIMIT, 500},
    {"Cabin Background Rate", "mGy", RADIATION, 0.01, 0.05, NO_LIMIT, 0.2, NO_LIMIT, 1},
    {"Gamma-H2AX Foci", "foci/cell", RADIATION, 0.05, 0.2, NO_LIMIT, 0.5, NO_LIMIT, 2},
    {"Dicentric Chromosomes", "/1000 cells", RADIATION, 0.5, 1.5, NO_LIMIT, 4, NO_LIMIT, 10},
    {"Micronuclei Frequency", "/1000 cells", RADIATION, 2, 10, NO_LIMIT, 20, NO_LIMIT, 40},
    {"DNA Repair Capacity", "%", RADIATION, 80, 100, 65, NO_LIMIT, 50, NO_LIMIT}
};

static const char *metric_ids[METRIC_COUNT] = {
    "heartRate", "systolic", "diastolic", "spo2", "temperature",
    "respiratoryRate", "hrv", "rbc", "wbc", "hemoglobin", "hematocrit",
    "platelets", "neutrophils", "lymphocytes", "monocytes", "eosinophils",
    "basophils", "immatureGranulocytes", "erythroblasts", "crp", "ferritin",
    "il6", "tnfAlpha", "cortisol", "troponin", "sodium", "potassium",
    "dailyDose", "cumulativeDose", "background", "gammaH2ax", "dicentrics",
    "micronuclei", "dnaRepair"
};
static const char *follow_up_tasks[TASK_COUNT] = {
    "Ask the care team whether an iron panel with ferritin is appropriate.",
    "Ask the care team whether a reticulocyte count should be added.",
    "Ask the care team whether a blood smear review is appropriate.",
    "Discuss with the care team whether a repeat blood count is needed.",
    "Log hydration and sleep for three days if the care team recommends it."
};

static Profile profiles[MAX_PROFILES];
static HealthRecord records[MAX_RECORDS];
static HealthRecord record_backup[MAX_RECORDS];
static size_t profile_count;
static size_t record_count;
static int active_profile = -1;

static const char *section_name(int section)
{
    switch (section) {
    case VITALS: return "Vital signs";
    case BLOOD: return "Blood analysis";
    case RADIATION: return "Radiation";
    default: return "Unknown";
    }
}

static const char *phase_name(int baseline)
{
    return baseline ? "Baseline" : "Flight";
}

static int read_line(const char *prompt, char *buffer, size_t size)
{
    size_t length;
    int ch;

    fputs(prompt, stdout);
    fflush(stdout);
    if (fgets(buffer, (int)size, stdin) == NULL) {
        return 0;
    }

    length = strlen(buffer);
    if (length > 0 && buffer[length - 1] == '\n') {
        buffer[--length] = '\0';
    } else if (!feof(stdin)) {
        while ((ch = getchar()) != '\n' && ch != EOF) {
        }
        puts("Input is too long; please try again.");
        return -1;
    }
    if (length > 0 && buffer[length - 1] == '\r') {
        buffer[--length] = '\0';
    }
    return 1;
}

static int read_required(const char *prompt, char *buffer, size_t size)
{
    int result;
    do {
        result = read_line(prompt, buffer, size);
        if (result == 0) return 0;
        if (result == 1 && buffer[0] != '\0') return 1;
        if (result == 1) puts("A value is required.");
    } while (1);
}

static int safe_text(const char *text)
{
    return strchr(text, '\t') == NULL && strchr(text, '\n') == NULL &&
           strchr(text, '\r') == NULL;
}

static int parse_double(const char *text, double *value)
{
    char *end;
    double parsed;

    errno = 0;
    parsed = strtod(text, &end);
    while (isspace((unsigned char)*end)) end++;
    if (text == end || *end != '\0' || errno == ERANGE || !isfinite(parsed)) {
        return 0;
    }
    *value = parsed;
    return 1;
}

static int read_number(const char *prompt, double *value, int optional)
{
    char input[64];
    int result;

    for (;;) {
        result = read_line(prompt, input, sizeof(input));
        if (result == 0) return 0;
        if (result < 0) continue;
        if (optional && input[0] == '\0') return 2;
        if (parse_double(input, value)) return 1;
        puts("Enter a finite number (or leave blank to skip).");
    }
}

static int valid_date(const char *date)
{
    int year, month, day, days_in_month;
    static const int month_days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

    if (strlen(date) != 10 || date[4] != '-' || date[7] != '-') return 0;
    for (int i = 0; i < 10; i++) {
        if (i != 4 && i != 7 && !isdigit((unsigned char)date[i])) return 0;
    }
    year = (date[0] - '0') * 1000 + (date[1] - '0') * 100 +
           (date[2] - '0') * 10 + date[3] - '0';
    month = (date[5] - '0') * 10 + date[6] - '0';
    day = (date[8] - '0') * 10 + date[9] - '0';
    if (month < 1 || month > 12) return 0;
    days_in_month = month_days[month - 1];
    if (month == 2 && (year % 400 == 0 || (year % 4 == 0 && year % 100 != 0))) {
        days_in_month = 29;
    }
    return day >= 1 && day <= days_in_month;
}

static int read_date(char date[11])
{
    char input[32];
    for (;;) {
        if (!read_required("Record date (YYYY-MM-DD): ", input, sizeof(input))) return 0;
        if (valid_date(input)) {
            memcpy(date, input, 11);
            return 1;
        }
        puts("Use a valid calendar date in YYYY-MM-DD format.");
    }
}

static int find_profile(const char *id)
{
    for (size_t i = 0; i < profile_count; i++) {
        if (strcmp(profiles[i].id, id) == 0) return (int)i;
    }
    return -1;
}

static int find_profile_by_card(const char *card_id)
{
    for (size_t i = 0; i < profile_count; i++) {
        if (profiles[i].card_id[0] != '\0' &&
            strcmp(profiles[i].card_id, card_id) == 0) return (int)i;
    }
    return -1;
}

static int find_record(const char *id, const char *date, int section, int baseline)
{
    for (size_t i = 0; i < record_count; i++) {
        if (records[i].section == section &&
            records[i].baseline == baseline &&
            strcmp(records[i].astronaut_id, id) == 0 &&
            strcmp(records[i].date, date) == 0) {
            return (int)i;
        }
    }
    return -1;
}

static int save_data(void)
{
    FILE *file = fopen(DATA_FILE, "w");
    if (file == NULL) {
        perror("Could not open VITAL data file for writing");
        return 0;
    }

    if (fprintf(file, "VITAL\t2\n") < 0) goto write_error;
    for (size_t i = 0; i < profile_count; i++) {
        char task_bits[TASK_COUNT + 1];
        for (int task = 0; task < TASK_COUNT; task++) {
            task_bits[task] = profiles[i].tasks_done[task] ? '1' : '0';
        }
        task_bits[TASK_COUNT] = '\0';
        if (fprintf(file, "P\t%s\t%s\t%s\t%s\t%s\n", profiles[i].id,
                    profiles[i].name, profiles[i].mission,
                    profiles[i].card_id[0] == '\0' ? "-" : profiles[i].card_id,
                    task_bits) < 0) goto write_error;
    }
    for (size_t i = 0; i < record_count; i++) {
        HealthRecord *record = &records[i];
        char ack_bits[METRIC_COUNT + 1];
        if (fprintf(file, "R\t%s\t%s\t%d\t%d", record->astronaut_id,
                    record->date, record->section, record->baseline) < 0) goto write_error;
        for (int m = 0; m < METRIC_COUNT; m++) {
            if (record->present[m]) {
                if (fprintf(file, "\t%.17g", record->values[m]) < 0) goto write_error;
            } else if (fprintf(file, "\tNA") < 0) {
                goto write_error;
            }
            ack_bits[m] = record->acknowledged[m] ? '1' : '0';
        }
        ack_bits[METRIC_COUNT] = '\0';
        if (fprintf(file, "\t%s", ack_bits) < 0) goto write_error;
        if (fputc('\n', file) == EOF) goto write_error;
    }
    if (fclose(file) != 0) {
        perror("Could not finish writing VITAL data file");
        return 0;
    }
    return 1;

write_error:
    perror("Could not write VITAL data file");
    fclose(file);
    return 0;
}

static int load_data(void)
{
    char line[4096];
    size_t line_number = 0;
    int version;
    FILE *file = fopen(DATA_FILE, "r");

    if (file == NULL) {
        if (errno == ENOENT) return 1;
        perror("Could not open VITAL data file");
        return 0;
    }
    if (fgets(line, sizeof(line), file) == NULL) {
        fprintf(stderr, "%s is empty or unreadable.\n", DATA_FILE);
        fclose(file);
        return 0;
    }
    line_number++;
    line[strcspn(line, "\r\n")] = '\0';
    if (strcmp(line, "VITAL\t1") == 0) {
        version = 1;
    } else if (strcmp(line, "VITAL\t2") == 0) {
        version = 2;
    } else {
        fprintf(stderr, "%s has an unsupported or invalid format.\n", DATA_FILE);
        fclose(file);
        return 0;
    }

    while (fgets(line, sizeof(line), file) != NULL) {
        char *fields[5 + METRIC_COUNT + 1];
        size_t field_count = 0;
        char *token;
        line_number++;
        if (strchr(line, '\n') == NULL && !feof(file)) {
            fprintf(stderr, "%s:%lu: record line is too long.\n", DATA_FILE,
                    (unsigned long)line_number);
            fclose(file);
            return 0;
        }
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '\0') continue;
        token = strtok(line, "\t");
        while (token != NULL && field_count < 5 + METRIC_COUNT + 1) {
            fields[field_count++] = token;
            token = strtok(NULL, "\t");
        }
        if (token != NULL || field_count == 0) goto invalid_line;

        if (strcmp(fields[0], "P") == 0) {
            size_t expected_fields = version == 1 ? 4 : 6;
            if (field_count != expected_fields || profile_count >= MAX_PROFILES ||
                strlen(fields[1]) >= sizeof(profiles[0].id) ||
                strlen(fields[2]) >= sizeof(profiles[0].name) ||
                strlen(fields[3]) >= sizeof(profiles[0].mission) ||
                find_profile(fields[1]) >= 0) goto invalid_line;
            strcpy(profiles[profile_count].id, fields[1]);
            strcpy(profiles[profile_count].name, fields[2]);
            strcpy(profiles[profile_count].mission, fields[3]);
            if (version == 2) {
                if (strlen(fields[4]) >= sizeof(profiles[0].card_id) ||
                    strlen(fields[5]) != TASK_COUNT) goto invalid_line;
                if (strcmp(fields[4], "-") != 0) {
                    strcpy(profiles[profile_count].card_id, fields[4]);
                }
                for (int task = 0; task < TASK_COUNT; task++) {
                    if (fields[5][task] != '0' && fields[5][task] != '1') goto invalid_line;
                    profiles[profile_count].tasks_done[task] =
                        (unsigned char)(fields[5][task] == '1');
                }
            }
            profile_count++;
        } else if (strcmp(fields[0], "R") == 0) {
            HealthRecord record = {0};
            char *end;
            long section;
            size_t expected_fields = version == 1 ? 4 + METRIC_COUNT :
                                     5 + METRIC_COUNT + 1;
            if (field_count != expected_fields || record_count >= MAX_RECORDS ||
                strlen(fields[1]) >= sizeof(record.astronaut_id) ||
                strlen(fields[2]) != 10 || find_profile(fields[1]) < 0 ||
                !valid_date(fields[2])) goto invalid_line;
            errno = 0;
            section = strtol(fields[3], &end, 10);
            if (errno != 0 || *end != '\0' ||
                (section != VITALS && section != BLOOD && section != RADIATION)) {
                goto invalid_line;
            }
            strcpy(record.astronaut_id, fields[1]);
            strcpy(record.date, fields[2]);
            record.section = (int)section;
            if (version == 2) {
                char *phase_end;
                long baseline = strtol(fields[4], &phase_end, 10);
                if (*phase_end != '\0' || (baseline != 0 && baseline != 1)) goto invalid_line;
                record.baseline = (int)baseline;
            }
            for (int m = 0; m < METRIC_COUNT; m++) {
                double value;
                int value_field = version == 1 ? 4 + m : 5 + m;
                if (strcmp(fields[value_field], "NA") != 0) {
                    if (!parse_double(fields[value_field], &value)) goto invalid_line;
                    record.values[m] = value;
                    record.present[m] = 1;
                }
            }
            if (version == 2) {
                const char *ack_bits = fields[5 + METRIC_COUNT];
                if (strlen(ack_bits) != METRIC_COUNT) goto invalid_line;
                for (int m = 0; m < METRIC_COUNT; m++) {
                    if (ack_bits[m] != '0' && ack_bits[m] != '1') goto invalid_line;
                    record.acknowledged[m] = (unsigned char)(ack_bits[m] == '1');
                }
            }
            records[record_count++] = record;
        } else {
            goto invalid_line;
        }
        continue;

invalid_line:
        fprintf(stderr, "%s:%lu: invalid data; refusing to load this file.\n",
                DATA_FILE, (unsigned long)line_number);
        fclose(file);
        return 0;
    }

    if (ferror(file)) {
        perror("Could not read VITAL data file");
        fclose(file);
        return 0;
    }
    if (fclose(file) != 0) {
        perror("Could not close VITAL data file");
        return 0;
    }
    return 1;
}

static const char *metric_status(int metric_index, double value)
{
    const Metric *metric = &metrics[metric_index];
    int is_vitals = metric->section == VITALS;

    if (!isnan(metric->critical_low) && value < metric->critical_low) return "CRITICAL";
    if (!isnan(metric->critical_high) && value > metric->critical_high) return "CRITICAL";
    if (isnan(metric->min) || isnan(metric->max)) return "NOT RATED";
    if (value >= metric->min && value <= metric->max) return "NORMAL";
    if (is_vitals) return "WARNING";

    if (value < metric->min) {
        if (!isnan(metric->warning_low) && value >= metric->warning_low) return "BORDERLINE";
        if (!isnan(metric->critical_low) && value > metric->critical_low) return "WARNING";
        return "LOW";
    }
    if (!isnan(metric->warning_high) && value <= metric->warning_high) return "BORDERLINE";
    if (!isnan(metric->critical_high) && value < metric->critical_high) return "WARNING";
    return "HIGH";
}

static int status_is_alert(const char *status)
{
    return strcmp(status, "NORMAL") != 0 && strcmp(status, "NOT RATED") != 0;
}

static int register_crew(void)
{
    Profile profile = {0};

    if (profile_count >= MAX_PROFILES) {
        puts("Profile storage is full.");
        return 1;
    }
    if (!read_required("Astronaut ID: ", profile.id, sizeof(profile.id)) ||
        !read_required("Name: ", profile.name, sizeof(profile.name)) ||
        !read_required("Mission / flight label: ", profile.mission, sizeof(profile.mission)) ||
        !read_required("Demo badge/card serial: ", profile.card_id, sizeof(profile.card_id))) {
        return 0;
    }
    if (!safe_text(profile.id) || !safe_text(profile.name) ||
        !safe_text(profile.mission) || !safe_text(profile.card_id)) {
        puts("Tabs and line breaks are not allowed.");
        return 1;
    }
    if (find_profile(profile.id) >= 0) {
        puts("That astronaut ID already exists.");
        return 1;
    }
    if (find_profile_by_card(profile.card_id) >= 0) {
        puts("That badge serial is already registered.");
        return 1;
    }
    profiles[profile_count++] = profile;
    if (!save_data()) return 0;
    active_profile = (int)profile_count - 1;
    puts("Badge registered and signed in. This is a local simulation, not NFC authentication.");
    return 1;
}

static int scan_crew_badge(void)
{
    char card_id[48];
    int profile_index;
    if (!read_required("Tap/enter demo badge serial: ", card_id, sizeof(card_id))) return 0;
    profile_index = find_profile_by_card(card_id);
    if (profile_index < 0) {
        puts("Badge not registered. Ask an authorized operator to register this crew profile.");
        return 1;
    }
    active_profile = profile_index;
    printf("Welcome, %s. Demo badge accepted locally.\n", profiles[profile_index].name);
    return 1;
}

static void list_profiles(void)
{
    if (profile_count == 0) {
        puts("No astronaut profiles have been added.");
        return;
    }
    puts("\nAstronaut profiles");
    puts("------------------");
    for (size_t i = 0; i < profile_count; i++) {
        printf("%s | %s | %s\n", profiles[i].id, profiles[i].name,
               profiles[i].mission);
    }
}

static int record_measurements(const char *astronaut_id)
{
    char date[11];
    char choice[16];
    char phase_choice[16];
    int section;
    int baseline;
    int existing;
    int changed = 0;
    HealthRecord record = {0};

    if (find_profile(astronaut_id) < 0) {
        puts("No profile has that ID. Add the profile first.");
        return 1;
    }
    puts("Record category: 1) Vital signs  2) Blood analysis  3) Radiation");
    if (!read_required("Select category: ", choice, sizeof(choice))) return 0;
    if (strcmp(choice, "1") == 0) section = VITALS;
    else if (strcmp(choice, "2") == 0) section = BLOOD;
    else if (strcmp(choice, "3") == 0) section = RADIATION;
    else {
        puts("Choose 1, 2, or 3.");
        return 1;
    }
    puts("Record period: 1) Pre-flight baseline  2) In-flight");
    if (!read_required("Select period: ", phase_choice, sizeof(phase_choice))) return 0;
    if (strcmp(phase_choice, "1") == 0) baseline = 1;
    else if (strcmp(phase_choice, "2") == 0) baseline = 0;
    else {
        puts("Choose 1 or 2.");
        return 1;
    }
    if (!read_date(date)) return 0;

    existing = find_record(astronaut_id, date, section, baseline);
    if (existing >= 0) {
        record = records[existing];
    } else {
        if (record_count >= MAX_RECORDS) {
            puts("Health record storage is full.");
            return 1;
        }
        strcpy(record.astronaut_id, astronaut_id);
        strcpy(record.date, date);
        record.section = section;
        record.baseline = baseline;
    }

    printf("\nEnter available %s measurements for the %s period; leave unknown values blank.\n",
           section_name(section), phase_name(baseline));
    for (int m = 0; m < METRIC_COUNT; m++) {
        double value;
        int result;
        if (metrics[m].section != section) continue;
        char prompt[192];
        snprintf(prompt, sizeof(prompt), "%s (%s): ", metrics[m].name, metrics[m].unit);
        result = read_number(prompt, &value, 1);
        if (result == 0) return 0;
        if (result == 1) {
            record.values[m] = value;
            record.present[m] = 1;
            changed = 1;
        }
    }
    if (!changed && existing < 0) {
        puts("No measurements entered; no record was saved.");
        return 1;
    }
    if (existing >= 0) {
        records[existing] = record;
    } else {
        records[record_count++] = record;
    }
    if (!save_data()) return 0;
    puts("Measurements saved.");
    return 1;
}

static int latest_record_for_phase(const char *astronaut_id, int section, int baseline)
{
    int latest = -1;
    for (size_t i = 0; i < record_count; i++) {
        if (records[i].section == section &&
            records[i].baseline == baseline &&
            strcmp(records[i].astronaut_id, astronaut_id) == 0 &&
            (latest < 0 || strcmp(records[i].date, records[latest].date) > 0)) {
            latest = (int)i;
        }
    }
    return latest;
}

static void show_dashboard(void)
{
    const char *astronaut_id = profiles[active_profile].id;
    int profile_index;
    int any_records = 0;

    profile_index = active_profile;
    printf("\nVITAL health summary for %s (%s) - %s\n",
           profiles[profile_index].name, profiles[profile_index].id,
           profiles[profile_index].mission);
    puts("Thresholds are prototype reference ranges, not a medical assessment.");

    for (int section = VITALS; section <= RADIATION; section++) {
        int record_index = latest_record_for_phase(astronaut_id, section, 0);
        if (record_index < 0) {
            record_index = latest_record_for_phase(astronaut_id, section, 1);
        }
        if (record_index < 0) continue;
        any_records = 1;
        printf("\n%s - %s (%s)\n", section_name(section), records[record_index].date,
               phase_name(records[record_index].baseline));
        for (int m = 0; m < METRIC_COUNT; m++) {
            const char *status;
            if (metrics[m].section != section) continue;
            if (!records[record_index].present[m]) {
                printf("  %-29s %9s %-14s %s\n", metrics[m].name, "--",
                       metrics[m].unit, "NOT AVAILABLE");
                continue;
            }
            status = metric_status(m, records[record_index].values[m]);
            printf("  %-29s %9.3f %-14s %s\n", metrics[m].name,
                   records[record_index].values[m], metrics[m].unit, status);
        }
    }
    if (!any_records) puts("\nNo health records are available for this profile.");
}

static void show_history(void)
{
    const char *astronaut_id = profiles[active_profile].id;
    int found = 0;

    printf("\nHealth record history for %s\n", astronaut_id);
    for (size_t i = 0; i < record_count; i++) {
        if (strcmp(records[i].astronaut_id, astronaut_id) != 0) continue;
        found = 1;
        printf("\n%s - %s (%s)\n", records[i].date, section_name(records[i].section),
               phase_name(records[i].baseline));
        for (int m = 0; m < METRIC_COUNT; m++) {
            if (metrics[m].section == records[i].section && records[i].present[m]) {
                printf("  %-29s %9.3f %-14s %s\n", metrics[m].name,
                       records[i].values[m], metrics[m].unit,
                       metric_status(m, records[i].values[m]));
            }
        }
    }
    if (!found) puts("No health records found.");
    puts("\nLatest baseline-to-flight comparison");
    for (int section = VITALS; section <= RADIATION; section++) {
        int baseline = latest_record_for_phase(astronaut_id, section, 1);
        int flight = latest_record_for_phase(astronaut_id, section, 0);
        if (baseline < 0 || flight < 0) continue;
        for (int m = 0; m < METRIC_COUNT; m++) {
            if (metrics[m].section != section || !records[baseline].present[m] ||
                !records[flight].present[m]) continue;
            printf("%-29s baseline %.3f -> flight %.3f %s (change %+.3f)\n",
                   metrics[m].name, records[baseline].values[m],
                   records[flight].values[m], metrics[m].unit,
                   records[flight].values[m] - records[baseline].values[m]);
        }
    }
}

static void show_alerts(const char *astronaut_id)
{
    int found = 0;

    printf("\nConfigured-range alerts for %s\n", astronaut_id);
    for (size_t i = 0; i < record_count; i++) {
        if (strcmp(records[i].astronaut_id, astronaut_id) != 0) continue;
        for (int m = 0; m < METRIC_COUNT; m++) {
            const char *status;
            if (metrics[m].section != records[i].section || !records[i].present[m]) continue;
            status = metric_status(m, records[i].values[m]);
            if (!status_is_alert(status)) continue;
            found = 1;
            printf("%s | %-19s | %-29s | %.3f %s | %s%s\n",
                   records[i].date, section_name(records[i].section), metrics[m].name,
                   records[i].values[m], metrics[m].unit, status,
                   records[i].acknowledged[m] ? " [ACK]" : "");
        }
    }
    if (!found) puts("No configured-range alerts for recorded values.");
    puts("Alerts are informational and use unvalidated prototype thresholds.");
}

static int read_menu_choice(int max_choice)
{
    char input[32];
    char *end;
    long choice;
    int result;

    for (;;) {
        result = read_line("\nSelect: ", input, sizeof(input));
        if (result == 0) return 0;
        if (result < 0) continue;
        errno = 0;
        choice = strtol(input, &end, 10);
        while (isspace((unsigned char)*end)) end++;
        if (errno == 0 && input != end && *end == '\0' &&
            choice >= 0 && choice <= max_choice) {
            return (int)choice;
        }
        printf("Enter a number from 0 to %d.\n", max_choice);
    }
}

static int parse_section(const char *text)
{
    if (strcmp(text, "vitals") == 0) return VITALS;
    if (strcmp(text, "blood") == 0) return BLOOD;
    if (strcmp(text, "radiation") == 0) return RADIATION;
    return 0;
}

static int parse_phase(const char *text, int *baseline)
{
    if (strcmp(text, "baseline") == 0) {
        *baseline = 1;
        return 1;
    }
    if (strcmp(text, "flight") == 0) {
        *baseline = 0;
        return 1;
    }
    return 0;
}

static int find_metric_id(const char *id)
{
    for (int m = 0; m < METRIC_COUNT; m++) {
        if (strcmp(metric_ids[m], id) == 0) return m;
    }
    return -1;
}

static int import_csv_file(const char *path)
{
    char line[512];
    int line_number = 0;
    size_t original_count = record_count;
    size_t imported_count = 0;
    FILE *file;

    if (record_count > 0) memcpy(record_backup, records, sizeof(records));
    file = fopen(path, "r");
    if (file == NULL) {
        perror("Could not open CSV file");
        return 0;
    }
    if (fgets(line, sizeof(line), file) == NULL) {
        fprintf(stderr, "%s is empty or unreadable.\n", path);
        fclose(file);
        return 0;
    }
    line_number++;
    line[strcspn(line, "\r\n")] = '\0';
    if (strcmp(line, "astronaut_id,date,phase,section,metric,value") != 0) {
        fprintf(stderr, "%s:%d: expected CSV header astronaut_id,date,phase,section,metric,value\n",
                path, line_number);
        fclose(file);
        return 0;
    }

    while (fgets(line, sizeof(line), file) != NULL) {
        char *fields[7];
        char *token;
        size_t field_count = 0;
        int section, metric_index, baseline;
        double value;
        int record_index;
        line_number++;
        if (strchr(line, '\n') == NULL && !feof(file)) {
            fprintf(stderr, "%s:%d: CSV row is too long.\n", path, line_number);
            goto import_error;
        }
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '\0') continue;
        token = strtok(line, ",");
        while (token != NULL && field_count < 7) {
            fields[field_count++] = token;
            token = strtok(NULL, ",");
        }
        if (token != NULL || field_count != 6 ||
            find_profile(fields[0]) < 0 ||
            !valid_date(fields[1]) ||
            !parse_phase(fields[2], &baseline) ||
            (section = parse_section(fields[3])) == 0 ||
            (metric_index = find_metric_id(fields[4])) < 0 ||
            metrics[metric_index].section != section ||
            !parse_double(fields[5], &value)) {
            fprintf(stderr, "%s:%d: invalid row or unknown profile/metric.\n",
                    path, line_number);
            goto import_error;
        }

        record_index = find_record(fields[0], fields[1], section, baseline);
        if (record_index < 0) {
            if (record_count >= MAX_RECORDS) {
                fprintf(stderr, "%s:%d: record storage is full.\n", path, line_number);
                goto import_error;
            }
            record_index = (int)record_count++;
            memset(&records[record_index], 0, sizeof(records[record_index]));
            strcpy(records[record_index].astronaut_id, fields[0]);
            strcpy(records[record_index].date, fields[1]);
            records[record_index].section = section;
            records[record_index].baseline = baseline;
        }
        records[record_index].values[metric_index] = value;
        records[record_index].present[metric_index] = 1;
        imported_count++;
    }
    if (ferror(file)) {
        perror("Could not read CSV file");
        goto import_error;
    }
    if (fclose(file) != 0) {
        perror("Could not close CSV file");
        memcpy(records, record_backup, sizeof(records));
        record_count = original_count;
        return 0;
    }
    if (imported_count == 0) {
        puts("CSV contained no measurements.");
        return 1;
    }
    if (!save_data()) {
        memcpy(records, record_backup, sizeof(records));
        record_count = original_count;
        return 0;
    }
    printf("Imported %lu measurements from %s.\n",
           (unsigned long)imported_count, path);
    return 1;

import_error:
    fclose(file);
    memcpy(records, record_backup, sizeof(records));
    record_count = original_count;
    puts("Import was rolled back; no rows from this file were saved.");
    return 0;
}

static int import_csv_prompt(void)
{
    char path[256];
    if (!read_required("CSV file path: ", path, sizeof(path))) return 0;
    return import_csv_file(path);
}

static int load_demo_snapshot(void)
{
    Profile previous = {0};
    int existing = find_profile("AST-001");
    int created = existing < 0;
    int index;

    if (created) {
        if (profile_count >= MAX_PROFILES) {
            puts("Profile storage is full.");
            return 1;
        }
        index = (int)profile_count++;
        strcpy(profiles[index].id, "AST-001");
        strcpy(profiles[index].name, "Alex Vance");
        strcpy(profiles[index].mission, "ARTEMIS-V / Starliner");
        strcpy(profiles[index].card_id, "DEMO-AST-001");
    } else {
        index = existing;
        previous = profiles[index];
        if (profiles[index].card_id[0] == '\0') {
            int card_owner = find_profile_by_card("DEMO-AST-001");
            if (card_owner >= 0 && card_owner != index) {
                puts("The demo badge serial is already assigned to another profile.");
                return 1;
            }
            strcpy(profiles[index].card_id, "DEMO-AST-001");
        }
    }

    if (!save_data() || !import_csv_file("demo_records.csv")) {
        if (created) {
            profile_count--;
            memset(&profiles[profile_count], 0, sizeof(profiles[profile_count]));
        } else {
            profiles[index] = previous;
        }
        save_data();
        return 1;
    }
    active_profile = index;
    printf("Loaded the supplied AST-001 snapshot and signed in as %s.\n",
           profiles[index].name);
    puts("Source values are a static demo, not live sensor or medical results.");
    return 1;
}

static void show_local_roster(void)
{
    list_profiles();
    puts("\nLocal roster overview (not authenticated or suitable for protected records)");
    puts("ID       | Crew member | Mission | Records | Range flags");
    for (size_t p = 0; p < profile_count; p++) {
        size_t profile_records = 0;
        size_t alerts = 0;
        for (size_t i = 0; i < record_count; i++) {
            if (strcmp(records[i].astronaut_id, profiles[p].id) != 0) continue;
            profile_records++;
            for (int m = 0; m < METRIC_COUNT; m++) {
                if (metrics[m].section == records[i].section && records[i].present[m] &&
                    status_is_alert(metric_status(m, records[i].values[m]))) alerts++;
            }
        }
        printf("%-8s | %-11s | %-7s | %7lu | %11lu\n",
               profiles[p].id, profiles[p].name, profiles[p].mission,
               (unsigned long)profile_records, (unsigned long)alerts);
    }
    if (profile_count == 0) puts("No crew profiles.");
    puts("This is an unprotected local demonstration; real admin authentication is not implemented.");
}

static void acknowledge_alerts(const char *astronaut_id)
{
    int alert_count = 0;
    char input[32];
    char *end;
    long selected;

    puts("\nUnacknowledged alerts");
    for (size_t i = 0; i < record_count; i++) {
        if (strcmp(records[i].astronaut_id, astronaut_id) != 0) continue;
        for (int m = 0; m < METRIC_COUNT; m++) {
            const char *status;
            if (metrics[m].section != records[i].section || !records[i].present[m] ||
                records[i].acknowledged[m]) continue;
            status = metric_status(m, records[i].values[m]);
            if (!status_is_alert(status)) continue;
            printf("%d) %s | %s | %.3f %s | %s\n", ++alert_count,
                   records[i].date, metrics[m].name, records[i].values[m],
                   metrics[m].unit, status);
        }
    }
    if (alert_count == 0) {
        puts("No alerts need acknowledgement.");
        return;
    }
    printf("Enter alert number to acknowledge (1-%d, or 0 to return): ", alert_count);
    if (read_line("", input, sizeof(input)) != 1) return;
    errno = 0;
    selected = strtol(input, &end, 10);
    while (isspace((unsigned char)*end)) end++;
    if (errno != 0 || *end != '\0' || selected < 0 || selected > alert_count) {
        puts("Invalid alert number.");
        return;
    }
    if (selected == 0) return;

    alert_count = 0;
    for (size_t i = 0; i < record_count; i++) {
        if (strcmp(records[i].astronaut_id, astronaut_id) != 0) continue;
        for (int m = 0; m < METRIC_COUNT; m++) {
            if (metrics[m].section != records[i].section || !records[i].present[m] ||
                records[i].acknowledged[m] ||
                !status_is_alert(metric_status(m, records[i].values[m]))) continue;
            if (++alert_count == selected) {
                records[i].acknowledged[m] = 1;
                if (!save_data()) {
                    records[i].acknowledged[m] = 0;
                    return;
                }
                puts("Alert acknowledgement saved locally.");
                return;
            }
        }
    }
}

static void manage_follow_up_tasks(int profile_index)
{
    int choice;
    for (;;) {
        puts("\nFollow-up checklist (informational; confirm plans with your care team)");
        for (int task = 0; task < TASK_COUNT; task++) {
            printf("%d) [%c] %s\n", task + 1,
                   profiles[profile_index].tasks_done[task] ? 'x' : ' ',
                   follow_up_tasks[task]);
        }
        puts("0) Return");
        choice = read_menu_choice(TASK_COUNT);
        if (choice == 0) return;
        profiles[profile_index].tasks_done[choice - 1] = 1;
        if (!save_data()) {
            profiles[profile_index].tasks_done[choice - 1] = 0;
            return;
        }
        puts("Checklist progress saved.");
    }
}

static int contains_case_insensitive(const char *text, const char *needle)
{
    size_t needle_length = strlen(needle);
    if (needle_length == 0) return 1;
    for (; *text != '\0'; text++) {
        size_t i = 0;
        while (i < needle_length && text[i] != '\0' &&
               tolower((unsigned char)text[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == needle_length) return 1;
    }
    return 0;
}

static void answer_offline_assistant(const char *astronaut_id)
{
    char query[256];
    if (!read_required("Ask the offline assistant: ", query, sizeof(query))) return;
    puts("\nOrbi (offline demo):");
    if (contains_case_insensitive(query, "warn") ||
        contains_case_insensitive(query, "alert")) {
        puts("I can only list configured demo-range flags; these thresholds are not clinically validated.");
        show_alerts(astronaut_id);
        return;
    }
    if (contains_case_insensitive(query, "test") ||
        contains_case_insensitive(query, "next") ||
        contains_case_insensitive(query, "follow")) {
        puts("I cannot order or recommend tests. Review any follow-up with a qualified medical professional.");
        manage_follow_up_tasks(active_profile);
        return;
    }
    if (contains_case_insensitive(query, "summar") ||
        contains_case_insensitive(query, "monitor") ||
        contains_case_insensitive(query, "baseline") ||
        contains_case_insensitive(query, "history")) {
        puts("Here are the recorded values and their configured demo ranges:");
        show_dashboard();
        puts("This is not a diagnosis. Ask a qualified medical professional to interpret real results.");
        return;
    }
    for (int m = 0; m < METRIC_COUNT; m++) {
        int record_index;
        if (!contains_case_insensitive(query, metrics[m].name) &&
            !contains_case_insensitive(query, metric_ids[m])) continue;
        record_index = latest_record_for_phase(astronaut_id, metrics[m].section, 0);
        if (record_index < 0) {
            record_index = latest_record_for_phase(astronaut_id, metrics[m].section, 1);
        }
        if (record_index < 0 || !records[record_index].present[m]) {
            printf("No %s result is available for this profile.\n", metrics[m].name);
        } else {
            printf("%s: %.3f %s (%s). Check the configured range with your care team.\n",
                   metrics[m].name, records[record_index].values[m], metrics[m].unit,
                   metric_status(m, records[record_index].values[m]));
        }
        puts("I can explain recorded values, but I cannot diagnose or replace professional review.");
        return;
    }
    puts("I can explain a recorded metric, summarize the configured ranges, list flags, or show follow-up tasks.");
    puts("I do not generate medical results or replace review by a qualified professional.");
}

static void simulate_blood_analysis(const char *astronaut_id)
{
    int record_index = latest_record_for_phase(astronaut_id, BLOOD, 0);
    if (record_index < 0) record_index = latest_record_for_phase(astronaut_id, BLOOD, 1);
    puts("\nSample analysis simulation");
    puts("NFC and analyzer hardware are not connected. No results will be invented.");
    for (int progress = 20; progress <= 100; progress += 20) {
        printf("Processing supplied local sample... %d%%\n", progress);
    }
    if (record_index < 0) {
        puts("Analysis unavailable: no blood measurements are recorded.");
        return;
    }
    printf("Displaying the existing %s record from %s:\n",
           phase_name(records[record_index].baseline), records[record_index].date);
    for (int m = 0; m < METRIC_COUNT; m++) {
        if (metrics[m].section == BLOOD && records[record_index].present[m]) {
            printf("  %-29s %9.3f %-14s %s\n", metrics[m].name,
                   records[record_index].values[m], metrics[m].unit,
                   metric_status(m, records[record_index].values[m]));
        }
    }
}

int main(void)
{
    int running = 1;

    if (!load_data()) return EXIT_FAILURE;
    puts("VITAL - Crew Health Records (C terminal edition)");
    puts("Local prototype only; no live sensors, production authentication, or mission-control sync.");

    while (running) {
        if (active_profile >= 0) {
            const char *astronaut_id = profiles[active_profile].id;
            int choice;
            printf("\nCrew portal - %s\n", profiles[active_profile].name);
            puts("1) Health dashboard");
            puts("2) Simulate blood analysis");
            puts("3) Record measurements");
            puts("4) Measurement history and baseline comparison");
            puts("5) Alerts and acknowledgement");
            puts("6) Follow-up checklist");
            puts("7) Offline Orbi assistant");
            puts("8) Sign out");
            puts("0) Save and exit");
            choice = read_menu_choice(8);
            switch (choice) {
            case 1:
                show_dashboard();
                break;
            case 2:
                simulate_blood_analysis(astronaut_id);
                break;
            case 3:
                if (!record_measurements(astronaut_id)) running = 0;
                break;
            case 4:
                show_history();
                break;
            case 5:
                show_alerts(astronaut_id);
                acknowledge_alerts(astronaut_id);
                break;
            case 6:
                manage_follow_up_tasks(active_profile);
                break;
            case 7:
                answer_offline_assistant(astronaut_id);
                break;
            case 8:
                active_profile = -1;
                puts("Signed out.");
                break;
            default:
                running = 0;
                break;
            }
        } else {
            puts("\nCrew access and local data");
            puts("1) Scan/enter demo crew badge");
            puts("2) Register crew profile and demo badge");
            puts("3) Load built-in AST-001 demo snapshot");
            puts("4) Import health measurements from CSV");
            puts("5) Local roster overview");
            puts("0) Save and exit");
            switch (read_menu_choice(5)) {
            case 1:
                if (!scan_crew_badge()) running = 0;
                break;
            case 2:
                if (!register_crew()) running = 0;
                break;
            case 3:
                if (!load_demo_snapshot()) running = 0;
                break;
            case 4:
                if (!import_csv_prompt()) running = 0;
                break;
            case 5:
                show_local_roster();
                break;
            default:
                running = 0;
                break;
            }
        }
    }
    if (!save_data()) return EXIT_FAILURE;
    puts("\nData saved. Goodbye.");
    return EXIT_SUCCESS;
}
