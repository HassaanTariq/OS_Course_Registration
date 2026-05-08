# University Course Registration System

Concurrent course registration simulation for the Operating Systems semester
project. The program uses POSIX threads in C and protects shared resources with
mutex locks.

## Implemented Requirements

- One student thread per registration requester.
- Shared course seats protected with per-course mutexes.
- Dedicated mutex for registration logs and summary counters.
- Timestamped logging of every success and failure.
- Duplicate registration prevention for each student.
- Priority handling through controlled delays: high-priority students begin
  registration attempts earlier than low-priority students.
- Deadlock prevention by locking only one course at a time and never nesting
  course locks.
- Mandatory contention scenario:
  - CS101 has 2 seats.
  - CS102 has 1 seat.
  - CS103 has 3 seats.
  - 10 student threads are created by default.
  - First 3 students are high priority.
  - Each student receives a randomized request order over these courses.

## Build

Use Linux or WSL because the project uses POSIX pthreads.

```bash
gcc -Wall -Wextra -pthread main.c data.c -o course_registration
```

## Run

Default mandatory demonstration:

```bash
./course_registration
```

Configurable stress test, from 10 to 200 students:

```bash
./course_registration 50
```

## Output

The program prints:

- Live thread activity.
- Timestamped registration log entries.
- Remaining seats per course.
- Total successful registrations.
- Total failed registrations.
- Total logged attempts.

## Synchronization Strategy

Each `Course` has its own mutex. A student thread locks the target course,
checks duplicate registration and available seats, updates the seat count if
possible, and unlocks the course. This makes seat check and decrement an atomic
critical section.

The global log and counters are protected separately by `log_lock`.

## Deadlock Prevention

Each registration attempt locks only one course mutex. No thread holds multiple
course locks at the same time, so circular wait cannot occur.
