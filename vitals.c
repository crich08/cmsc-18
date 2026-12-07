#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include <conio.h>
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#else
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#endif

#define MAX_PROFILES 100
#define MAX_RECORDS 1000
#define TASK_COUNT 5
#define DATA_FILE "vitals_data.tsv"
#define TEMP_DATA_FILE DATA_FILE ".tmp"
#define METRIC_COUNT 32
#define PREVIOUS_METRIC_COUNT 27
#define LEGACY_METRIC_COUNT 34

/* These values identify which kind of measurements a record contains. */
enum Section {
    VITALS = 1,
    BLOOD = 2,
    LEGACY_RADIATION = 3
};

/* A profile stores patient details. A health record stores one dated visit. */
typedef struct {
    char id[32];
    char name[80];
    char card_id[48];
    char birthday[11];
    int reference_sex;
    unsigned char tasks_done[TASK_COUNT];
} Profile;

typedef struct {
    char patient_id[32];
    char date[11];
    int section;
    int baseline;
    double values[METRIC_COUNT];
    unsigned char present[METRIC_COUNT];
    unsigned char acknowledged[METRIC_COUNT];
} HealthRecord;

typedef struct {
    int column;
    const char *name;
    const char *unit;
    int weight;
} CbcTest;

/* Keep the original TSV columns so existing patient files can still be read.
   Reference intervals: Mayo Clinic Laboratories and Michigan Medicine MLabs. */
static const CbcTest cbc_tests[] = {
    {7,  "Red Blood Cell Count",   "10^6/uL", 1},
    {8,  "White Blood Cell Count", "10^3/uL", 2},
    {9,  "Hemoglobin",            "g/dL", 2},
    {10, "Hematocrit",             "%", 1},
    {11, "Platelet Count",         "10^3/uL", 2},
    {27, "MCV",                   "fL", 1},
    {28, "MCH",                   "pg", 1},
    {29, "MCHC",                  "g/dL", 1},
    {30, "RDW",                   "%", 1},
    {31, "MPV",                   "fL", 1}
};
#define CBC_TEST_COUNT (sizeof(cbc_tests) / sizeof(cbc_tests[0]))

typedef struct {
    int start_age;
    double male_min, male_max, female_min, female_max;
} CbcInterval;

/* Starting ages are completed months, except the four infant bands:
   -4 = birth, -3 = 15 days, -2 = 35 days, -1 = 56 days. */
static const CbcInterval cbc_intervals[CBC_TEST_COUNT][12] = {
    {
        {-4, 4.1, 5.55, 4.12, 5.74},
        {-3, 3.16, 4.63, 3.32, 4.8},
        {-2, 3.02, 4.22, 2.93, 3.87},
        {-1, 3.43, 4.8, 3.45, 4.75},
        {6, 4.03, 5.07, 3.97, 5.01},
        {24, 3.89, 4.97, 3.84, 4.92},
        {36, 4, 5.1, 4, 5.1},
        {72, 4.1, 5.2, 4.1, 5.2},
        {132, 4.2, 5.3, 4.1, 5.1},
        {180, 4.3, 5.7, 3.8, 5},
        {216, 4.35, 5.65, 3.92, 5.13}
    },
    {
        {-4, 8, 15.4, 8.2, 14.6},
        {-3, 7.8, 15.9, 8.4, 14.4},
        {-2, 8.1, 15, 7.1, 14.7},
        {-1, 6.5, 13.3, 6, 13.3},
        {6, 6, 13.5, 6.5, 13},
        {24, 5.1, 13.4, 4.9, 13.2},
        {36, 4.4, 12.9, 4.4, 12.9},
        {72, 3.8, 10.4, 3.8, 10.4},
        {216, 3.4, 9.6, 3.4, 9.6}
    },
    {
        {-4, 13.9, 19.1, 13.4, 20},
        {-3, 10, 15.3, 10.8, 14.6},
        {-2, 8.9, 12.7, 9.2, 11.4},
        {-1, 9.6, 12.4, 9.9, 12.4},
        {6, 10.1, 12.5, 10.2, 12.7},
        {24, 10.2, 12.7, 10.2, 12.7},
        {36, 11.4, 14.3, 11.4, 14.3},
        {72, 11.5, 14.3, 11.5, 14.3},
        {108, 11.8, 14.7, 11.8, 14.7},
        {132, 12.4, 15.7, 11.9, 14.8},
        {180, 13.3, 16.9, 11.9, 14.8},
        {216, 13.2, 16.6, 11.6, 15}
    },
    {
        {-4, 39.8, 53.6, 39.6, 57.2},
        {-3, 30.5, 45, 32, 44.5},
        {-2, 26.8, 37.5, 27.7, 35.1},
        {-1, 28.6, 37.2, 29.5, 37.1},
        {6, 30.8, 37.8, 30.9, 37.9},
        {24, 31, 37.7, 31.2, 37.8},
        {36, 34, 42, 34, 42},
        {96, 35, 43, 35, 43},
        {144, 38, 47, 35, 43},
        {192, 40, 50, 35, 43},
        {216, 38.3, 48.6, 35.5, 44.9}
    },
    {
        {-4, 218, 419, 144, 449},
        {-3, 248, 586, 279, 571},
        {-2, 229, 562, 331, 597},
        {-1, 244, 529, 247, 580},
        {6, 206, 445, 214, 459},
        {24, 202, 403, 189, 394},
        {36, 187, 445, 187, 445},
        {72, 187, 400, 187, 400},
        {120, 177, 381, 177, 381},
        {168, 139, 320, 158, 362},
        {216, 135, 317, 157, 371}
    },
    /* Additional CBC indices from Michigan Medicine MLabs. */
    {
        {0, 98, 120, 98, 120},
        {1, 85, 123, 85, 123},
        {2, 77, 115, 77, 115},
        {3, 74, 108, 74, 108},
        {6, 70, 90, 70, 90},
        {12, 75, 90, 75, 90},
        {60, 75, 95, 75, 95},
        {192, 79, 99, 79, 99}
    },
    {
        {0, 30, 42, 30, 42},
        {1, 26, 38, 26, 38},
        {3, 24, 32, 24, 32},
        {60, 24, 35, 24, 35},
        {192, 27, 32, 27, 32}
    },
    {
        {0, 32, 35, 32, 35}
    },
    {
        {0, 11.5, 15, 11.5, 15}
    },
    {
        {0, 9, 12.2, 9, 12.2}
    }
};
static const size_t cbc_interval_counts[] = {11, 9, 12, 11, 11, 8, 5, 1, 1, 1};

typedef struct {
    int column;
    const char *name;
    const char *unit;
    double min, max;
} VitalSign;

/* Resting adult reference ranges from MedlinePlus. */
static const VitalSign vital_signs[] = {
    {0, "Pulse",                    "bpm",         60, 100},
    {1, "Systolic blood pressure",  "mmHg",        90, 120},
    {2, "Diastolic blood pressure", "mmHg",        60, 80},
    {3, "Oxygen saturation",        "%",           95, 100},
    {4, "Temperature",             "C",           36.5, 37.3},
    {5, "Respiratory rate",         "breaths/min", 12, 18}
};
#define VITAL_SIGN_COUNT (sizeof(vital_signs) / sizeof(vital_signs[0]))

static Profile profiles[MAX_PROFILES];
static HealthRecord records[MAX_RECORDS];
static size_t profile_count;
static size_t record_count;
static int active_profile = -1;

/* Return the visit label used in menus and reports. */
static const char *phase_name(int baseline)
{
    return baseline ? "Baseline" : "Follow-up";
}

/* Read one line from the terminal and report if it was too long or unavailable. */
static int read_line(const char *prompt, char *buffer, size_t size)
{
    size_t length;
    int ch;

    fputs(prompt, stdout);
    fflush(stdout);
    if (fgets(buffer, (int)size, stdin) == NULL) {
        if (ferror(stdin)) {
            perror("\nCould not read terminal input");
        } else {
            puts("\nTerminal input ended. Run .\\vitals.exe in an interactive terminal to continue.");
        }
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
    if (year == 0 || month < 1 || month > 12) return 0;
    days_in_month = month_days[month - 1];
    if (month == 2 && (year % 400 == 0 || (year % 4 == 0 && year % 100 != 0))) {
        days_in_month = 29;
    }
    return day >= 1 && day <= days_in_month;
}

static int read_date(const char *prompt, char date[11])
{
    char input[32];
    for (;;) {
        if (!read_required(prompt, input, sizeof(input))) return 0;
        if (valid_date(input)) {
            memcpy(date, input, 11);
            return 1;
        }
        puts("Use a valid calendar date in YYYY-MM-DD format.");
    }
}

/* Convert a calendar date to a day number for the newborn week bands. */
static long date_day(const char *date)
{
    int year = atoi(date);
    int month = atoi(date + 5);
    int day = atoi(date + 8);
    if (month <= 2) {
        year--;
        month += 12;
    }
    return 365L * year + year / 4 - year / 100 + year / 400 +
           (153 * (month - 3) + 2) / 5 + day;
}

static int age_in_months(const char *birthday, const char *date)
{
    return (atoi(date) - atoi(birthday)) * 12 +
           atoi(date + 5) - atoi(birthday + 5) -
           (atoi(date + 8) < atoi(birthday + 8));
}

static int find_profile(const char *id)
{
    for (size_t i = 0; i < profile_count; i++) {
        if (strcmp(profiles[i].id, id) == 0) return (int)i;
    }
    return -1;
}

static int find_record(const char *id, const char *date, int section, int baseline)
{
    for (size_t i = 0; i < record_count; i++) {
        if (records[i].section == section &&
            records[i].baseline == baseline &&
            strcmp(records[i].patient_id, id) == 0 &&
            strcmp(records[i].date, date) == 0) {
            return (int)i;
        }
    }
    return -1;
}

/* Write all profiles and records to the data file. */
static int save_data(void)
{
    char temp_path[sizeof(TEMP_DATA_FILE) + 16];
    FILE *file = NULL;

    /* Reserve a staging file without touching any leftover or active saves. */
    for (unsigned int attempt = 0; attempt < 100; attempt++) {
        snprintf(temp_path, sizeof(temp_path), "%s.%u", TEMP_DATA_FILE, attempt);
#ifdef _WIN32
        int descriptor = _open(temp_path, _O_WRONLY | _O_CREAT | _O_EXCL | _O_TEXT,
                               _S_IREAD | _S_IWRITE);
        if (descriptor >= 0) {
            file = _fdopen(descriptor, "w");
            if (file == NULL) {
                int saved_error = errno;
                _close(descriptor);
                remove(temp_path);
                errno = saved_error;
            }
            break;
        }
#else
        file = fopen(temp_path, "wx");
        if (file != NULL) break;
#endif
        if (errno != EEXIST) break;
    }
    if (file == NULL) {
        perror("Could not open a temporary VITAL data file for writing");
        return 0;
    }

    if (fprintf(file, "VITAL\t5\n") < 0) goto write_error;
    for (size_t i = 0; i < profile_count; i++) {
        char task_bits[TASK_COUNT + 1];
        for (int task = 0; task < TASK_COUNT; task++) {
            task_bits[task] = profiles[i].tasks_done[task] ? '1' : '0';
        }
        task_bits[TASK_COUNT] = '\0';
        if (fprintf(file, "P\t%s\t%s\t%s\t%s\t%s\t%d\n", profiles[i].id,
                    profiles[i].name,
                    profiles[i].card_id[0] == '\0' ? "-" : profiles[i].card_id,
                    task_bits, profiles[i].birthday[0] ? profiles[i].birthday : "-",
                    profiles[i].reference_sex) < 0) goto write_error;
    }
    for (size_t i = 0; i < record_count; i++) {
        HealthRecord *record = &records[i];
        char ack_bits[METRIC_COUNT + 1];
        if (fprintf(file, "R\t%s\t%s\t%d\t%d", record->patient_id,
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
        remove(temp_path);
        return 0;
    }
#ifdef _WIN32
    if (!MoveFileExA(temp_path, DATA_FILE, MOVEFILE_REPLACE_EXISTING)) {
        fprintf(stderr, "Could not replace %s (Windows error %lu).\n",
                DATA_FILE, (unsigned long)GetLastError());
#else
    if (rename(temp_path, DATA_FILE) != 0) {
        perror("Could not replace VITAL data file");
#endif
        remove(temp_path);
        return 0;
    }
    return 1;

write_error:
    perror("Could not write VITAL data file");
    fclose(file);
    remove(temp_path);
    return 0;
}

/* Read saved patient records, including older versions of the file. */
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
    } else if (strcmp(line, "VITAL\t3") == 0) {
        version = 3;
    } else if (strcmp(line, "VITAL\t4") == 0) {
        version = 4;
    } else if (strcmp(line, "VITAL\t5") == 0) {
        version = 5;
    } else {
        fprintf(stderr, "%s has an unsupported or invalid format.\n", DATA_FILE);
        fclose(file);
        return 0;
    }

    while (fgets(line, sizeof(line), file) != NULL) {
        char *fields[5 + LEGACY_METRIC_COUNT + 1];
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
        while (token != NULL && field_count < 5 + LEGACY_METRIC_COUNT + 1) {
            fields[field_count++] = token;
            token = strtok(NULL, "\t");
        }
        if (token != NULL || field_count == 0) goto invalid_line;

        if (strcmp(fields[0], "P") == 0) {
            size_t expected_fields = version == 1 ? 4 : (version == 2 ? 6 : (version == 3 ? 5 : 7));
            if (field_count != expected_fields || profile_count >= MAX_PROFILES ||
                strlen(fields[1]) >= sizeof(profiles[0].id) ||
                strlen(fields[2]) >= sizeof(profiles[0].name) ||
                find_profile(fields[1]) >= 0) goto invalid_line;
            strcpy(profiles[profile_count].id, fields[1]);
            strcpy(profiles[profile_count].name, fields[2]);
            if (version >= 2) {
                const char *card_id = fields[version == 2 ? 4 : 3];
                const char *task_bits = fields[version == 2 ? 5 : 4];
                if (strlen(card_id) >= sizeof(profiles[0].card_id) ||
                    strlen(task_bits) != TASK_COUNT) goto invalid_line;
                if (strcmp(card_id, "-") != 0) {
                    strcpy(profiles[profile_count].card_id, card_id);
                }
                for (int task = 0; task < TASK_COUNT; task++) {
                    if (task_bits[task] != '0' && task_bits[task] != '1') goto invalid_line;
                    profiles[profile_count].tasks_done[task] =
                        (unsigned char)(task_bits[task] == '1');
                }
            }
            if (version >= 4) {
                if (strcmp(fields[5], "-") != 0) {
                    if (!valid_date(fields[5])) goto invalid_line;
                    strcpy(profiles[profile_count].birthday, fields[5]);
                }
                if (strlen(fields[6]) != 1 || fields[6][0] < '0' || fields[6][0] > '2') {
                    goto invalid_line;
                }
                profiles[profile_count].reference_sex = fields[6][0] - '0';
            }
            profile_count++;
        } else if (strcmp(fields[0], "R") == 0) {
            HealthRecord record = {0};
            char *end;
            long section;
            int stored_metrics = version < 3 ? LEGACY_METRIC_COUNT :
                                 version < 5 ? PREVIOUS_METRIC_COUNT : METRIC_COUNT;
            int retained_metrics = version < 5 ? PREVIOUS_METRIC_COUNT : METRIC_COUNT;
            size_t expected_fields = version == 1 ? 4 + stored_metrics : 6 + stored_metrics;
            if (field_count != expected_fields || record_count >= MAX_RECORDS ||
                strlen(fields[1]) >= sizeof(record.patient_id) ||
                strlen(fields[2]) != 10 || find_profile(fields[1]) < 0 ||
                !valid_date(fields[2])) goto invalid_line;
            errno = 0;
            section = strtol(fields[3], &end, 10);
            if (errno != 0 || *end != '\0' ||
                (section != VITALS && section != BLOOD &&
                 !(version < 3 && section == LEGACY_RADIATION))) {
                goto invalid_line;
            }
            /* Keep the vital signs and blood results from older data files. */
            if (section == LEGACY_RADIATION) continue;
            strcpy(record.patient_id, fields[1]);
            strcpy(record.date, fields[2]);
            record.section = (int)section;
            if (version >= 2) {
                char *phase_end;
                long baseline = strtol(fields[4], &phase_end, 10);
                if (*phase_end != '\0' || (baseline != 0 && baseline != 1)) goto invalid_line;
                record.baseline = (int)baseline;
            }
            for (int m = 0; m < retained_metrics; m++) {
                double value;
                int value_field = version == 1 ? 4 + m : 5 + m;
                if (strcmp(fields[value_field], "NA") != 0) {
                    if (!parse_double(fields[value_field], &value)) goto invalid_line;
                    record.values[m] = value;
                    record.present[m] = 1;
                }
            }
            if (version >= 2) {
                const char *ack_bits = fields[5 + stored_metrics];
                if (strlen(ack_bits) != (size_t)stored_metrics) goto invalid_line;
                for (int m = 0; m < retained_metrics; m++) {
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

static int read_menu_choice(int max_choice);
static int select_menu(const char *title, const char *const *labels, const int *values, int count, int initial);
static void show_dashboard(void);
static int record_visit(const char *patient_id, int baseline, int selection);

/* Read one measurement, or let the user leave it blank to skip it. */
static int read_measurement(HealthRecord *record, int column, const char *name, const char *unit)
{
    double value;
    char prompt[128];
    int entered;
    snprintf(prompt, sizeof(prompt), "%s (%s): ", name, unit);
    for (;;) {
        entered = read_number(prompt, &value, 1);
        if (entered != 1) return entered;
        if (value >= 0 && (strcmp(unit, "%") != 0 || value <= 100)) break;
        puts(strcmp(unit, "%") == 0 ? "Enter a percentage from 0 to 100." :
                                      "Enter a nonnegative result.");
    }
    record->values[column] = value;
    record->present[column] = 1;
    return 1;
}

static int read_measurements(HealthRecord *record)
{
    int changed = 0;
    int is_cbc = record->section == BLOOD;
    size_t count = is_cbc ? CBC_TEST_COUNT : VITAL_SIGN_COUNT;
    puts(is_cbc ? "\nEnter CBC results. Press Enter to skip a field." :
                  "\nEnter vital signs. Press Enter to skip a field.");
    if (is_cbc) puts("For WBC and platelets, use thousands/uL (for example, 7.5 for 7,500/uL).");
    for (size_t i = 0; i < count; i++) {
        int entered = is_cbc ?
            read_measurement(record, cbc_tests[i].column, cbc_tests[i].name, cbc_tests[i].unit) :
            read_measurement(record, vital_signs[i].column, vital_signs[i].name, vital_signs[i].unit);
        if (entered == 0) return 0;
        if (entered == 1) changed = 1;
    }
    return changed ? 2 : 1;
}

static int select_measurements(void)
{
    static const char *const labels[] = {
        "CBC results",
        "Vital signs",
        "Both vital signs and CBC results",
        "Skip entry"
    };
    static const int values[] = {1, 2, 3, 0};
    return select_menu("Enter measurements", labels, values, 4, 0);
}

static int record_initial_visit(const char *patient_id)
{
    int selection = select_measurements();
    if (selection <= 0) return 1;
    return record_visit(patient_id, 1, selection);
}

static int read_reference_details(Profile *profile)
{
    static const char *const labels[] = {
        "Male",
        "Female",
        "Unknown or prefer not to specify"
    };
    static const int values[] = {1, 2, 0};
    if (!read_date("Birthday (YYYY-MM-DD): ", profile->birthday)) return 0;
    profile->reference_sex = select_menu("Sex used for CBC reference ranges", labels, values, 3, 0);
    if (profile->reference_sex < 0) profile->reference_sex = 0;
    return 1;
}

/* Create a patient profile, save it, and optionally enter the first visit. */
static int register_patient(void)
{
    Profile profile = {0};

    if (profile_count >= MAX_PROFILES) {
        puts("Profile storage is full.");
        return 1;
    }
    /* Choose the first unused ID, including when earlier IDs were entered manually. */
    int number = 1;
    do {
        snprintf(profile.id, sizeof(profile.id), "P%03d", number++);
    } while (find_profile(profile.id) >= 0);
    printf("Assigned patient ID: %s\n", profile.id);
    if (!read_required("Patient name: ", profile.name, sizeof(profile.name))) return 0;
    if (!safe_text(profile.name)) {
        puts("Tabs and line breaks are not allowed.");
        return 1;
    }
    if (!read_reference_details(&profile)) return 0;
    profiles[profile_count++] = profile;
    if (!save_data()) {
        profile_count--;
        return 1;
    }
    active_profile = (int)profile_count - 1;
    puts("Patient profile created and opened.");
    return record_initial_visit(profile.id);
}

/* Find a saved patient and make that profile active. */
static int open_patient(void)
{
    char patient_id[sizeof(profiles[0].id)];
    if (profile_count == 0) {
        puts("No patients are saved. Choose Register patient.");
        return 1;
    }
    puts("\nSaved patients");
    for (size_t i = 0; i < profile_count; i++) {
        printf("  %s  %s\n", profiles[i].id, profiles[i].name);
    }
    if (!read_required("Enter a patient ID from the list: ", patient_id, sizeof(patient_id))) return 0;
    int profile_index = find_profile(patient_id);
    if (profile_index < 0) {
        puts("No saved patient has that ID.");
        return 1;
    }
    if (!profiles[profile_index].birthday[0]) {
        Profile previous = profiles[profile_index];
        puts("Add a birthday and reference setting for this saved patient.");
        if (!read_reference_details(&profiles[profile_index])) {
            profiles[profile_index] = previous;
            return 0;
        }
        if (!save_data()) {
            profiles[profile_index] = previous;
            return 1;
        }
    }
    active_profile = profile_index;
    printf("Opened record for %s.\n", profiles[profile_index].name);
    return 1;
}

/* Collect the visit first, then save its measurements together. */
static int record_visit(const char *patient_id, int baseline, int selection)
{
    char date[11];
    HealthRecord entries[2] = {0};
    HealthRecord previous[2];
    int indices[2];
    size_t count = 0;
    size_t added = 0;
    size_t original_count = record_count;
    const Profile *patient = &profiles[active_profile];

    do {
        if (!read_date("Visit date (YYYY-MM-DD): ", date)) return 0;
        if (strcmp(date, patient->birthday) < 0) puts("Visit date must be on or after the birthday.");
    } while (strcmp(date, patient->birthday) < 0);

    for (int section = VITALS; section <= BLOOD; section++) {
        if ((selection == 1 && section != BLOOD) || (selection == 2 && section != VITALS)) continue;
        HealthRecord record = {0};
        int index = find_record(patient_id, date, section, baseline);
        if (index >= 0) {
            record = records[index];
        } else {
            strcpy(record.patient_id, patient_id);
            strcpy(record.date, date);
            record.section = section;
            record.baseline = baseline;
        }
        int entered = read_measurements(&record);
        if (entered == 0) return 0;
        if (entered == 1) continue;
        entries[count] = record;
        indices[count++] = index;
        if (index < 0) added++;
    }

    if (count == 0) {
        puts("No new measurements entered.");
        return 1;
    }
    if (added > MAX_RECORDS - record_count) {
        puts("Health record storage is full.");
        return 1;
    }
    for (size_t i = 0; i < count; i++) {
        if (indices[i] >= 0) {
            previous[i] = records[indices[i]];
            records[indices[i]] = entries[i];
        } else {
            records[record_count++] = entries[i];
        }
    }
    if (!save_data()) {
        for (size_t i = 0; i < count; i++) {
            if (indices[i] >= 0) records[indices[i]] = previous[i];
        }
        record_count = original_count;
        return 1;
    }
    puts("Measurements saved.");
    show_dashboard();
    return 1;
}

static int record_measurements(const char *patient_id)
{
    static const char *const phase_labels[] = {
        "Baseline (first visit)",
        "Follow-up (later visit)",
        "Return to patient menu"
    };
    static const int phase_values[] = {1, 2, 0};
    int selection = select_measurements();
    if (selection <= 0) return 1;
    int choice = select_menu("Visit type", phase_labels, phase_values, 3, 0);
    if (choice <= 0) return 1;
    return record_visit(patient_id, choice == 1, selection);
}

/* Find the newest record of one type. A follow-up wins if dates are equal. */
static const HealthRecord *latest_record(const char *patient_id, int section)
{
    const HealthRecord *latest = NULL;
    for (size_t i = 0; i < record_count; i++) {
        const HealthRecord *record = &records[i];
        if (record->section != section || strcmp(record->patient_id, patient_id) != 0) continue;
        if (latest == NULL || strcmp(record->date, latest->date) > 0 ||
            (strcmp(record->date, latest->date) == 0 && !record->baseline)) {
            latest = record;
        }
    }
    return latest;
}

static void show_vital_signs(const Profile *patient)
{
    const HealthRecord *record = latest_record(patient->id, VITALS);
    puts("\nVital signs");
    if (record == NULL) {
        puts("No vital signs recorded.");
        return;
    }
    printf("Visit date: %s (%s)\n", record->date, phase_name(record->baseline));
    int adult = patient->birthday[0] && age_in_months(patient->birthday, record->date) >= 216;
    puts(adult ? "Resting adult reference ranges: MedlinePlus." :
                 "Recorded readings. Adult reference ranges are omitted for this visit.");
    for (size_t i = 0; i < VITAL_SIGN_COUNT; i++) {
        const VitalSign *sign = &vital_signs[i];
        printf("  %-25s ", sign->name);
        if (!record->present[sign->column]) {
            puts("NOT ENTERED");
            continue;
        }
        double value = record->values[sign->column];
        printf("%8.2f %s", value, sign->unit);
        if (adult) {
            const char *position = value < sign->min ? "LOW" :
                                   value > sign->max ? "HIGH" : "NORMAL";
            printf("  %s (range %g to %g)", position, sign->min, sign->max);
        }
        putchar('\n');
    }
}

/* Display the latest CBC and calculate its weighted out-of-range score. */
static void show_dashboard(void)
{
    const Profile *patient = &profiles[active_profile];
    const HealthRecord *record = latest_record(patient->id, BLOOD);
    int out_of_range_weight = 0;
    int total_weight = 0;
    size_t entered_count = 0;

    show_vital_signs(patient);
    printf("\nCBC evaluation for %s (%s)\n", patient->name, patient->id);
    if (record == NULL) {
        puts("CBC evaluation: No CBC results available.");
        return;
    }
    printf("Test date: %s (%s)\n", record->date, phase_name(record->baseline));
    int has_reference = patient->birthday[0] && patient->reference_sex &&
                        strcmp(record->date, patient->birthday) >= 0;
    int age = has_reference ? age_in_months(patient->birthday, record->date) : 0;
    int age_band = age;
    if (has_reference && age < 6) {
        long days = date_day(record->date) - date_day(patient->birthday);
        age_band = days < 15 ? -4 : days < 35 ? -3 : days < 56 ? -2 : -1;
    }
    if (has_reference) {
        printf("Age at test: %d years, %d months (%s reference intervals).\n",
               age / 12, age % 12, patient->reference_sex == 1 ? "male" : "female");
        puts("Reference intervals: Mayo Clinic Laboratories.");
    } else {
        puts("CBC scoring requires a known reference sex and a test date on or after the birthday.");
    }
    puts("Additional CBC index intervals: Michigan Medicine MLabs.");
    for (size_t i = 0; i < CBC_TEST_COUNT; i++) {
        const CbcTest *test = &cbc_tests[i];
        int column = test->column;
        printf("  %-23s ", test->name);
        if (!record->present[column]) {
            puts("NOT ENTERED");
            continue;
        }
        double value = record->values[column];
        entered_count++;
        if (!has_reference) {
            printf("%8.3f %-8s UNRATED\n", value, test->unit);
            continue;
        }
        int reference_age = i < 5 ? age_band : age;
        const CbcInterval *interval = cbc_intervals[i];
        for (size_t j = 1; j < cbc_interval_counts[i] && cbc_intervals[i][j].start_age <= reference_age; j++) {
            interval = &cbc_intervals[i][j];
        }
        double min = patient->reference_sex == 1 ? interval->male_min : interval->female_min;
        double max = patient->reference_sex == 1 ? interval->male_max : interval->female_max;
        const char *position = value < min ? "LOW" : value > max ? "HIGH" : "NORMAL";
        printf("%8.3f %-8s %s (normal range %g to %g)\n",
               value, test->unit, position, min, max);
        if (value < min || value > max) out_of_range_weight += test->weight;
        total_weight += test->weight;
    }

    printf("\nCBC results entered: %lu / %lu\n",
           (unsigned long)entered_count, (unsigned long)CBC_TEST_COUNT);
    if (!has_reference && entered_count) {
        puts("CBC evaluation: No applicable reference profile.");
        return;
    }
    if (total_weight == 0) {
        puts("CBC evaluation: Insufficient results.");
        return;
    }

    printf("Weighted results outside normal range: %.1f%% (%d of %d)\n",
           100.0 * out_of_range_weight / total_weight, out_of_range_weight, total_weight);
    if (entered_count < CBC_TEST_COUNT) {
        puts("Final CBC evaluation: Incomplete CBC (enter all ten results for a final category).");
    } else if (2 * out_of_range_weight >= total_weight) {
        puts("Final CBC evaluation: Critical condition (at least half the weighted results are outside range).");
    } else if (out_of_range_weight > 0) {
        puts("Final CBC evaluation: Relatively fine (some results are outside range).");
    } else {
        puts("Final CBC evaluation: Absolutely healthy (all ten CBC results are in range).");
    }
    puts("Final categories use the project scoring rule. A CBC alone cannot establish overall health.");
}

static void show_history(void)
{
    const char *patient_id = profiles[active_profile].id;
    int found = 0;

    puts("\nMeasurement history");
    for (size_t i = 0; i < record_count; i++) {
        const HealthRecord *record = &records[i];
        if (strcmp(record->patient_id, patient_id) != 0) continue;
        found = 1;
        int is_cbc = record->section == BLOOD;
        printf("\n%s - %s (%s)\n", record->date, is_cbc ? "CBC" : "Vital signs",
               phase_name(record->baseline));
        size_t count = is_cbc ? CBC_TEST_COUNT : VITAL_SIGN_COUNT;
        for (size_t j = 0; j < count; j++) {
            int column = is_cbc ? cbc_tests[j].column : vital_signs[j].column;
            if (!record->present[column]) continue;
            const char *name = is_cbc ? cbc_tests[j].name : vital_signs[j].name;
            const char *unit = is_cbc ? cbc_tests[j].unit : vital_signs[j].unit;
            printf("  %-25s %8.3f %s\n", name, record->values[column], unit);
        }
    }
    if (!found) puts("No measurements found.");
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
        if (input == end) {
            printf("Enter a number from 0 to %d.\n", max_choice);
            continue;
        }
        while (isspace((unsigned char)*end)) end++;
        if (errno == 0 && *end == '\0' &&
            choice >= 0 && choice <= max_choice) {
            return (int)choice;
        }
        printf("Enter a number from 0 to %d.\n", max_choice);
    }
}

/* Single-key input for the arrow-key menus. */
enum {
    KEY_NONE = 0,
    KEY_UP = 1000,
    KEY_DOWN,
    KEY_ENTER,
    KEY_ABORT
};

static int terminal_ready = -1; /* -1 = not probed yet, 0 = not interactive, 1 = arrow keys usable */
static int input_ended = 0;

#ifdef _WIN32
static void enter_raw_mode(void)
{
    /* _getch() already reads single keys without echo on a console. */
}

static void leave_raw_mode(void)
{
}

static int keys_available(void)
{
    if (input_ended) return 0;
    if (terminal_ready < 0) {
        terminal_ready = 0;
        if (_isatty(_fileno(stdin)) && _isatty(_fileno(stdout))) {
            HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
            DWORD mode = 0;
            if (out != INVALID_HANDLE_VALUE && GetConsoleMode(out, &mode)) {
                /* Let the console interpret the ANSI cursor movements used to redraw menus. */
                SetConsoleMode(out, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
            }
            terminal_ready = 1;
        }
    }
    return terminal_ready;
}

static int read_key(void)
{
    int ch = _getch();
    if (ch == 0 || ch == 0xE0) {
        switch (_getch()) {
        case 72: return KEY_UP;   /* up arrow */
        case 80: return KEY_DOWN; /* down arrow */
        default: return KEY_NONE;
        }
    }
    if (ch == 27 && _kbhit()) { /* VT-style ESC [ A / ESC [ B */
        int a = _getch();
        if (a == '[' && _kbhit()) {
            int b = _getch();
            if (b == 'A') return KEY_UP;
            if (b == 'B') return KEY_DOWN;
        }
        return KEY_NONE;
    }
    if (ch == '\r' || ch == '\n') return KEY_ENTER;
    if (ch == 3) return KEY_ABORT; /* Ctrl+C */
    return KEY_NONE;
}
#else
static struct termios saved_termios;
static int raw_mode_active = 0;

static void enter_raw_mode(void)
{
    struct termios raw;

    if (raw_mode_active || !isatty(STDIN_FILENO)) return;
    if (tcgetattr(STDIN_FILENO, &saved_termios) != 0) return;
    raw = saved_termios;
    raw.c_lflag &= ~(tcflag_t)(ICANON | ECHO);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSANOW, &raw) == 0) raw_mode_active = 1;
}

static void leave_raw_mode(void)
{
    if (raw_mode_active) {
        tcsetattr(STDIN_FILENO, TCSANOW, &saved_termios);
        tcflush(STDIN_FILENO, TCIFLUSH); /* drop keys typed while the menu was open */
        raw_mode_active = 0;
    }
}

static int keys_available(void)
{
    if (input_ended) return 0;
    if (terminal_ready < 0) {
        terminal_ready = (isatty(STDIN_FILENO) && isatty(STDOUT_FILENO)) ? 1 : 0;
    }
    return terminal_ready;
}

static int read_key(void)
{
    unsigned char ch;

    if (read(STDIN_FILENO, &ch, 1) != 1) return KEY_ABORT;
    if (ch == '\r' || ch == '\n') return KEY_ENTER;
    if (ch == 3) return KEY_ABORT; /* Ctrl+C */
    if (ch != 27) return KEY_NONE; /* not an escape sequence */
    {
        struct termios t;
        unsigned char seq[2];
        int result = KEY_NONE;

        if (tcgetattr(STDIN_FILENO, &t) != 0) return KEY_NONE;
        t.c_cc[VMIN] = 0;
        t.c_cc[VTIME] = 1; /* 0.1 s, so a lone Esc key does not block */
        tcsetattr(STDIN_FILENO, TCSANOW, &t);
        if (read(STDIN_FILENO, &seq[0], 1) == 1 && seq[0] == '[' &&
            read(STDIN_FILENO, &seq[1], 1) == 1) {
            if (seq[1] == 'A') result = KEY_UP;
            else if (seq[1] == 'B') result = KEY_DOWN;
        }
        t.c_cc[VMIN] = 1;
        t.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSANOW, &t);
        return result;
    }
}
#endif

/* BIOS-style full-screen menu helpers. */
static int terminal_width(void)
{
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO info;
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (out != INVALID_HANDLE_VALUE && GetConsoleScreenBufferInfo(out, &info)) {
        int width = info.srWindow.Right - info.srWindow.Left + 1;
        if (width >= 20) return width;
    }
#else
    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col >= 20) return ws.ws_col;
#endif
    return 80;
}

static void clear_screen(void)
{
    fputs("\033[H\033[2J\033[3J", stdout);
}

/* Clear the terminal and draw one fresh menu screen: a centered inverse-video
   title bar, horizontally centered option rows, and a key hint at the bottom. */
static void draw_menu_screen(const char *title, const char *const *labels, int count, int selected)
{
    int width = terminal_width();
    int title_len = (int)strlen(title);
    int title_pad = (width - title_len) / 2;
    int i, j;

    clear_screen();
    if (title_pad < 0) title_pad = 0;
    fputs("\033[7m", stdout);
    for (j = 0; j < title_pad; j++) fputc(' ', stdout);
    fputs(title, stdout);
    for (j = title_pad + title_len; j < width; j++) fputc(' ', stdout);
    fputs("\033[0m\n\n", stdout);

    for (i = 0; i < count; i++) {
        char row[256];
        int row_len, pad;
        snprintf(row, sizeof(row), "%s %s", i == selected ? ">" : " ", labels[i]);
        row_len = (int)strlen(row);
        pad = (width - row_len) / 2;
        if (pad < 0) pad = 0;
        for (j = 0; j < pad; j++) fputc(' ', stdout);
        if (i == selected) fputs("\033[7m", stdout);
        fputs(row, stdout);
        if (i == selected) fputs("\033[0m", stdout);
        fputc('\n', stdout);
    }

    {
        static const char hint[] = "Up/Down: move   Enter: select";
        int hint_pad = (width - (int)(sizeof(hint) - 1)) / 2;
        if (hint_pad < 0) hint_pad = 0;
        fputc('\n', stdout);
        for (j = 0; j < hint_pad; j++) fputc(' ', stdout);
        fputs(hint, stdout);
        fputc('\n', stdout);
    }
    fflush(stdout);
}

/* BIOS-style arrow-key menu: the terminal is cleared and the menu redrawn as a
   fresh screen for each menu and each cursor move; Up/Down moves, Enter confirms.
   values[] maps each menu row to the choice code the rest of the program uses.
   Returns the selected value, or -1 when terminal input has ended.
   In a non-interactive session (piped input) it falls back to numbered input. */
static int select_menu(const char *title, const char *const *labels, const int *values, int count, int initial)
{
    int selected = initial;
    int i;

    if (selected < 0 || selected >= count) selected = 0;

    if (!keys_available()) {
        int choice;
        for (i = 0; i < count; i++) {
            printf("%d) %s\n", values[i], labels[i]);
        }
        choice = read_menu_choice(count - 1);
        for (i = 0; i < count; i++) {
            if (values[i] == choice) return values[i];
        }
        return -1;
    }

    enter_raw_mode();
    draw_menu_screen(title, labels, count, selected);
    for (;;) {
        int key = read_key();
        if (key == KEY_ABORT) {
            input_ended = 1;
            leave_raw_mode();
            clear_screen();
            return -1;
        }
        if (key == KEY_UP) {
            selected = (selected + count - 1) % count;
        } else if (key == KEY_DOWN) {
            selected = (selected + 1) % count;
        } else if (key == KEY_ENTER) {
            leave_raw_mode();
            clear_screen();
            return values[selected];
        } else {
            continue;
        }
        draw_menu_screen(title, labels, count, selected);
    }
}

int main(void)
{
    int running = 1;

    /* Load saved information, then keep showing menus until the user exits. */
    puts("VITAL - Vital Signs and CBC Evaluation (C terminal edition)");
    puts("For classroom use with sample health records.");

    /* A failed load may leave partial data in memory. Retry from an empty state. */
    while (!load_data()) {
        static const char *const labels[] = {"Retry loading patient data", "Exit"};
        static const int values[] = {1, 0};
        if (select_menu("Patient data", labels, values, 2, 0) <= 0) return EXIT_SUCCESS;
        memset(profiles, 0, sizeof(profiles));
        profile_count = 0;
        record_count = 0;
    }

    while (running) {
        if (active_profile >= 0) {
            const char *patient_id = profiles[active_profile].id;
            static const char *const labels[] = {
                "View vital signs and CBC evaluation",
                "Enter or update measurements",
                "View past measurements",
                "Return to main menu",
                "Save and exit"
            };
            static const int values[] = {1, 2, 3, 4, 0};
            char title[160];
            int choice;
            snprintf(title, sizeof(title), "Patient record - %s", profiles[active_profile].name);
            choice = select_menu(title, labels, values, 5, 0);
            if (choice < 0) choice = 0;
            switch (choice) {
            case 1:
                show_dashboard();
                break;
            case 2:
                if (!record_measurements(patient_id)) running = 0;
                break;
            case 3:
                show_history();
                break;
            case 4:
                active_profile = -1;
                break;
            default:
                running = 0;
                break;
            }
        } else {
            static const char *const labels[] = {
                "Open a saved patient",
                "Register a patient and enter measurements",
                "Save and exit"
            };
            static const int values[] = {1, 2, 0};
            int choice;
            choice = select_menu("Main menu", labels, values, 3, 0);
            if (choice < 0) choice = 0;
            switch (choice) {
            case 1:
                if (!open_patient()) running = 0;
                break;
            case 2:
                if (!register_patient()) running = 0;
                break;
            default:
                running = 0;
                break;
            }
        }
    }
    while (!save_data()) {
        static const char *const labels[] = {"Retry saving", "Exit without saving"};
        static const int values[] = {1, 0};
        if (select_menu("Save data", labels, values, 2, 0) <= 0) return EXIT_SUCCESS;
    }
    puts("\nData saved. Goodbye.");
    return EXIT_SUCCESS;
}
