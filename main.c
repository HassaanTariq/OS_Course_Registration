#include "data.h"

typedef struct {
    Student *student;
    StartGate *gate;
} ThreadArgs;

/*
 * Sleeps for a small number of milliseconds to simulate scheduling differences
 * and priority behavior without relying on non-standard busy waiting.
 */
static void sleep_ms(long milliseconds) {
    struct timespec delay;
    delay.tv_sec = milliseconds / 1000;
    delay.tv_nsec = (milliseconds % 1000) * 1000000L;
    nanosleep(&delay, NULL);
}

/*
 * Prints a single registration attempt immediately after it is logged. The log
 * mutex is reused here only to keep console lines from different threads from
 * interleaving.
 */
static void print_attempt(Student *student, Course *course, const char *reason) {
    pthread_mutex_lock(&log_lock);
    printf("[THREAD] Student %d (%s) -> %s : %s\n",
           student->student_id,
           priority_name(student->priority),
           course->course_id,
           reason);
    pthread_mutex_unlock(&log_lock);
}

/*
 * Runs the work performed by one student thread. Each thread waits at a common
 * start gate, applies a small priority-based delay, and then attempts its
 * requested courses one at a time.
 */
static void *student_thread(void *arg) {
    ThreadArgs *thread_args = (ThreadArgs *)arg;
    Student *student = thread_args->student;
    char reason[NAME_LEN];

    wait_for_start(thread_args->gate);

    if (student->priority == PRIORITY_HIGH) {
        sleep_ms(10);
    } else {
        sleep_ms(60);
    }

    for (int i = 0; i < student->request_count; i++) {
        int course_index = student->requested_courses[i];
        Course *course = &courses[course_index];
        int success = try_register(student, course_index, reason, sizeof(reason));

        add_log(student->student_id, course->course_id, student->priority, success, reason);
        print_attempt(student, course, reason);

        sleep_ms(15 + ((student->student_id + i) % 5) * 10);
    }

    return NULL;
}

/*
 * Reads an optional command-line argument for the number of student threads.
 * Invalid input falls back to the mandatory 10-student demonstration size.
 */
static int parse_student_count(int argc, char **argv) {
    if (argc < 2) {
        return DEFAULT_STUDENTS;
    }

    char *end = NULL;
    long value = strtol(argv[1], &end, 10);

    if (end == argv[1] || *end != '\0') {
        fprintf(stderr, "[WARN] Invalid student count '%s'. Using %d.\n",
                argv[1], DEFAULT_STUDENTS);
        return DEFAULT_STUDENTS;
    }

    if (value < MIN_STUDENTS) {
        return MIN_STUDENTS;
    }

    if (value > MAX_STUDENTS) {
        return MAX_STUDENTS;
    }

    return (int)value;
}

/*
 * Program entry point. It initializes shared data, creates one thread per
 * student request, waits for clean termination, and prints logs and summary
 * statistics required by the project brief.
 */
int main(int argc, char **argv) {
    int requested_students = parse_student_count(argc, argv);
    pthread_t threads[MAX_STUDENTS];
    ThreadArgs args[MAX_STUDENTS];
    StartGate gate;

    printf("========================================\n");
    printf(" University Course Registration System\n");
    printf(" POSIX Threads + Mutex Synchronization\n");
    printf("========================================\n\n");

    srand((unsigned int)time(NULL));

    init_courses();
    init_students(requested_students);
    reset_start_gate(&gate, student_count);

    printf("\n[SYSTEM] Creating %d concurrent student threads...\n", student_count);

    for (int i = 0; i < student_count; i++) {
        args[i].student = &students[i];
        args[i].gate = &gate;

        if (pthread_create(&threads[i], NULL, student_thread, &args[i]) != 0) {
            fprintf(stderr, "[ERROR] Failed to create thread for student %d.\n",
                    students[i].student_id);
            exit(EXIT_FAILURE);
        }
    }

    for (int i = 0; i < student_count; i++) {
        if (pthread_join(threads[i], NULL) != 0) {
            fprintf(stderr, "[ERROR] Failed to join thread for student %d.\n",
                    students[i].student_id);
            exit(EXIT_FAILURE);
        }
    }

    printf("\n[SYSTEM] All student threads terminated cleanly.\n");

    print_registration_logs();
    print_final_summary();

    pthread_mutex_destroy(&gate.lock);
    pthread_cond_destroy(&gate.cond);
    destroy_courses();
    pthread_mutex_destroy(&log_lock);

    return 0;
}
