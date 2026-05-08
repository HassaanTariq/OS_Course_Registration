#include "data.h"

Course courses[MAX_COURSES];
Student students[MAX_STUDENTS];
RegistrationLog log_entries[MAX_LOG_ENTRIES];
int course_count = 0;
int student_count = 0;
int log_count = 0;
int total_success = 0;
int total_failed = 0;
pthread_mutex_t log_lock = PTHREAD_MUTEX_INITIALIZER;

/*
 * Copies one statically configured course into the global course table and
 * initializes the course mutex that protects its seat counter.
 */
static void add_course(const char *id, const char *name, int seats) {
    if (course_count >= MAX_COURSES) {
        fprintf(stderr, "[ERROR] Cannot add more than %d courses.\n", MAX_COURSES);
        exit(EXIT_FAILURE);
    }

    snprintf(courses[course_count].course_id, COURSE_ID_LEN, "%s", id);
    snprintf(courses[course_count].course_name, NAME_LEN, "%s", name);
    courses[course_count].total_seats = seats;
    courses[course_count].available_seats = seats;

    if (pthread_mutex_init(&courses[course_count].lock, NULL) != 0) {
        fprintf(stderr, "[ERROR] Failed to initialize mutex for %s.\n", id);
        exit(EXIT_FAILURE);
    }

    course_count++;
}

/*
 * Initializes the shared course data before any student threads are created.
 * The first three courses match the mandatory demonstration scenario from the
 * project brief: CS101 has 2 seats, CS102 has 1 seat, and CS103 has 3 seats.
 */
void init_courses(void) {
    course_count = 0;

    add_course("CS101", "Operating Systems", 2);
    add_course("CS102", "Data Structures", 1);
    add_course("CS103", "Database Systems", 3);
    add_course("CS104", "Computer Networks", 4);
    add_course("CS105", "Software Engineering", 4);
    add_course("CS106", "Algorithms", 3);

    printf("[SYSTEM] %d courses initialized.\n", course_count);
}

/*
 * Initializes the requested number of students. The first three students are
 * high priority, and every student receives a randomized three-course request
 * list over CS101, CS102, and CS103 to create the mandatory contention case.
 */
void init_students(int num_students) {
    if (num_students < MIN_STUDENTS) {
        fprintf(stderr, "[WARN] Minimum demonstration size is %d students. Using %d.\n",
                MIN_STUDENTS, MIN_STUDENTS);
        num_students = MIN_STUDENTS;
    }

    if (num_students > MAX_STUDENTS) {
        fprintf(stderr, "[WARN] Requested %d students exceeds %d. Using %d.\n",
                num_students, MAX_STUDENTS, MAX_STUDENTS);
        num_students = MAX_STUDENTS;
    }

    student_count = num_students;
    log_count = 0;
    total_success = 0;
    total_failed = 0;

    for (int i = 0; i < student_count; i++) {
        students[i].student_id = 1000 + i;
        snprintf(students[i].name, NAME_LEN, "Student_%04d", students[i].student_id);
        students[i].priority = (i < 3) ? PRIORITY_HIGH : PRIORITY_LOW;
        students[i].request_count = MAX_ATTEMPTS;
        students[i].reg_count = 0;

        for (int j = 0; j < MAX_COURSES; j++) {
            students[i].registered_courses[j] = -1;
        }

        for (int j = 0; j < MAX_ATTEMPTS; j++) {
            students[i].requested_courses[j] = j;
        }

        for (int j = MAX_ATTEMPTS - 1; j > 0; j--) {
            int swap_index = rand() % (j + 1);
            int temp = students[i].requested_courses[j];
            students[i].requested_courses[j] = students[i].requested_courses[swap_index];
            students[i].requested_courses[swap_index] = temp;
        }
    }

    printf("[SYSTEM] %d students initialized (%d high priority).\n",
           student_count, student_count < 3 ? student_count : 3);
}

/*
 * Releases mutex resources associated with courses. This function is called
 * after all student threads have joined and no shared course data is in use.
 */
void destroy_courses(void) {
    for (int i = 0; i < course_count; i++) {
        pthread_mutex_destroy(&courses[i].lock);
    }
}

/*
 * Prepares a reusable start gate so all student threads can begin their
 * registration work at approximately the same time.
 */
void reset_start_gate(StartGate *gate, int total_threads) {
    if (pthread_mutex_init(&gate->lock, NULL) != 0 ||
        pthread_cond_init(&gate->cond, NULL) != 0) {
        fprintf(stderr, "[ERROR] Failed to initialize start gate.\n");
        exit(EXIT_FAILURE);
    }

    gate->ready_count = 0;
    gate->total_threads = total_threads;
    gate->released = 0;
}

/*
 * Blocks each student thread until every student thread has reached the gate.
 * The final arriving thread broadcasts the release signal.
 */
void wait_for_start(StartGate *gate) {
    pthread_mutex_lock(&gate->lock);
    gate->ready_count++;

    if (gate->ready_count == gate->total_threads) {
        gate->released = 1;
        pthread_cond_broadcast(&gate->cond);
    } else {
        while (!gate->released) {
            pthread_cond_wait(&gate->cond, &gate->lock);
        }
    }

    pthread_mutex_unlock(&gate->lock);
}

/*
 * Converts the numeric priority value into the text used in logs and console
 * output.
 */
const char *priority_name(int priority) {
    return priority == PRIORITY_HIGH ? "HIGH" : "LOW";
}

/*
 * Checks whether a student already has a course in their registration list.
 * This enforces the rule that the same student cannot register for one course
 * more than once.
 */
int already_registered(Student *student, int course_index) {
    for (int i = 0; i < student->reg_count; i++) {
        if (student->registered_courses[i] == course_index) {
            return 1;
        }
    }

    return 0;
}

/*
 * Attempts to register one student for one course. The course mutex protects
 * the check-and-update of available seats, keeping the critical section atomic
 * and preventing race conditions or negative seat counts.
 */
int try_register(Student *student, int course_index, char *reason, size_t reason_size) {
    if (course_index < 0 || course_index >= course_count) {
        snprintf(reason, reason_size, "Invalid Course");
        return 0;
    }

    Course *course = &courses[course_index];
    pthread_mutex_lock(&course->lock);

    if (already_registered(student, course_index)) {
        snprintf(reason, reason_size, "Duplicate Request");
        pthread_mutex_unlock(&course->lock);
        return 0;
    }

    if (course->available_seats <= 0) {
        snprintf(reason, reason_size, "Failed No Seats");
        pthread_mutex_unlock(&course->lock);
        return 0;
    }

    course->available_seats--;
    student->registered_courses[student->reg_count] = course_index;
    student->reg_count++;
    snprintf(reason, reason_size, "Success");

    pthread_mutex_unlock(&course->lock);
    return 1;
}

/*
 * Appends one timestamped registration result to the global log. A dedicated
 * log mutex protects the shared log buffer and aggregate counters.
 */
void add_log(int student_id, const char *course_id, int priority, int success, const char *reason) {
    pthread_mutex_lock(&log_lock);

    if (log_count >= MAX_LOG_ENTRIES) {
        fprintf(stderr, "[WARN] Log buffer full; dropping log entry.\n");
        pthread_mutex_unlock(&log_lock);
        return;
    }

    RegistrationLog *entry = &log_entries[log_count++];
    entry->student_id = student_id;
    snprintf(entry->course_id, COURSE_ID_LEN, "%s", course_id);
    entry->priority = priority;
    entry->success = success;
    snprintf(entry->reason, NAME_LEN, "%s", reason);
    entry->timestamp = time(NULL);

    if (success) {
        total_success++;
    } else {
        total_failed++;
    }

    pthread_mutex_unlock(&log_lock);
}

/*
 * Prints all stored registration attempts in chronological insertion order.
 * The output includes timestamp, student ID, course ID, priority, and result.
 */
void print_registration_logs(void) {
    char time_buffer[32];

    printf("\n==============================\n");
    printf("      REGISTRATION LOGS\n");
    printf("==============================\n");
    printf("%-20s %-10s %-8s %-8s %-18s\n",
           "Timestamp", "Student", "Course", "Priority", "Result");
    printf("---------------------------------------------------------------------\n");

    pthread_mutex_lock(&log_lock);
    for (int i = 0; i < log_count; i++) {
        struct tm *local = localtime(&log_entries[i].timestamp);
        strftime(time_buffer, sizeof(time_buffer), "%Y-%m-%d %H:%M:%S", local);

        printf("%-20s %-10d %-8s %-8s %-18s\n",
               time_buffer,
               log_entries[i].student_id,
               log_entries[i].course_id,
               priority_name(log_entries[i].priority),
               log_entries[i].reason);
    }
    pthread_mutex_unlock(&log_lock);
}

/*
 * Prints final course allocation and aggregate statistics after all student
 * threads have terminated. It also reports any negative seat count as a
 * synchronization error, which should never occur.
 */
void print_final_summary(void) {
    printf("\n==============================\n");
    printf("   FINAL REGISTRATION SUMMARY\n");
    printf("==============================\n");
    printf("%-8s %-24s %-12s %-10s\n", "Course", "Name", "Used/Total", "Remaining");
    printf("------------------------------------------------------------\n");

    for (int i = 0; i < course_count; i++) {
        int used = courses[i].total_seats - courses[i].available_seats;
        printf("%-8s %-24s %4d/%-7d %-10d\n",
               courses[i].course_id,
               courses[i].course_name,
               used,
               courses[i].total_seats,
               courses[i].available_seats);

        if (courses[i].available_seats < 0) {
            printf("[BUG] %s has a negative seat count.\n", courses[i].course_id);
        }
    }

    printf("------------------------------------------------------------\n");
    printf("Total successful registrations : %d\n", total_success);
    printf("Total failed registrations     : %d\n", total_failed);
    printf("Total logged attempts          : %d\n", log_count);
}
