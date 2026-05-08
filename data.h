#ifndef DATA_H
#define DATA_H

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAX_COURSES          10
#define MAX_STUDENTS        200
#define MIN_STUDENTS         10
#define DEFAULT_STUDENTS     10
#define MAX_LOG_ENTRIES    2000
#define COURSE_ID_LEN        10
#define NAME_LEN             50
#define MAX_ATTEMPTS          3

#define PRIORITY_LOW          1
#define PRIORITY_HIGH         2

typedef struct {
    char course_id[COURSE_ID_LEN];
    char course_name[NAME_LEN];
    int total_seats;
    int available_seats;
    pthread_mutex_t lock;
} Course;

typedef struct {
    int student_id;
    char name[NAME_LEN];
    int priority;
    int requested_courses[MAX_ATTEMPTS];
    int request_count;
    int registered_courses[MAX_COURSES];
    int reg_count;
} Student;

typedef struct {
    int student_id;
    char course_id[COURSE_ID_LEN];
    int priority;
    int success;
    char reason[NAME_LEN];
    time_t timestamp;
} RegistrationLog;

typedef struct {
    pthread_mutex_t lock;
    pthread_cond_t cond;
    int ready_count;
    int total_threads;
    int released;
} StartGate;

extern Course courses[MAX_COURSES];
extern Student students[MAX_STUDENTS];
extern RegistrationLog log_entries[MAX_LOG_ENTRIES];
extern int course_count;
extern int student_count;
extern int log_count;
extern int total_success;
extern int total_failed;
extern pthread_mutex_t log_lock;

void init_courses(void);
void init_students(int num_students);
void destroy_courses(void);
void reset_start_gate(StartGate *gate, int total_threads);
void wait_for_start(StartGate *gate);
const char *priority_name(int priority);
int already_registered(Student *student, int course_index);
int try_register(Student *student, int course_index, char *reason, size_t reason_size);
void add_log(int student_id, const char *course_id, int priority, int success, const char *reason);
void print_registration_logs(void);
void print_final_summary(void);

#endif
