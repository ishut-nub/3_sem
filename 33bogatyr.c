#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <errno.h>
#include <sys/random.h>
#include <sys/wait.h>

#define N 33
#define NAME_SIZE 16
#define HELLO 1
#define SING 2
#define STOP 3

struct message {
    int type;
    unsigned char name[NAME_SIZE];
    size_t pos;
    int remaining;
};

void write_all(int fd, const void *buf, size_t size)
{
    const unsigned char *p = buf;
    while (size > 0) {
        ssize_t bytes = write(fd, p, size);
        if (bytes < 0 && errno == EINTR)
            continue;
        if (bytes <= 0) {
            if (bytes == 0)
                errno = EIO;
            perror("write");
            _exit(1);
        }
        p += bytes;
        size -= bytes;
    }
}

void read_all(int fd, void *buf, size_t size)
{
    unsigned char *p = buf;
    while (size > 0) {
        ssize_t bytes = read(fd, p, size);
        if (bytes < 0 && errno == EINTR)
            continue;
        if (bytes < 0) {
            perror("read");
            _exit(1);
        }
        if (bytes == 0) {
            perror("pipe closed\n");
            _exit(1);
        }
        p += bytes;
        size -= bytes;
    }
}

void random_name(unsigned char *name)
{
    size_t pos = 0;
    while (pos < NAME_SIZE) {
        ssize_t bytes = getrandom(name + pos, NAME_SIZE - pos, 0);
        if (bytes < 0 && errno == EINTR)
            continue;
        if (bytes <= 0) {
            if (bytes == 0)
                errno = EIO;
            perror("getrandom");
            _exit(1);
        }
        pos += bytes;
    }
}

int compare_names(const void *a, const void *b)
{
    return memcmp(a, b, NAME_SIZE);
}

int discover_names(int in, int out)
{
    unsigned char my_name[NAME_SIZE];
    unsigned char names[N][NAME_SIZE];

    while (1) {
        random_name(my_name);
        memcpy(names[0], my_name, NAME_SIZE);
        struct message msg = {0};
        msg.type = HELLO;
        memcpy(msg.name, my_name, NAME_SIZE);

        // Each name passes through the other 32 bogatyrs.
        for (int i = 1; i < N; i++) {
            write_all(out, &msg, sizeof(msg));
            read_all(in, &msg, sizeof(msg));
            memcpy(names[i], msg.name, NAME_SIZE);
        }

        qsort(names, N, NAME_SIZE, compare_names);
        int collision = 0;
        for (int i = 1; i < N; i++) {
            if (memcmp(names[i - 1], names[i], NAME_SIZE) == 0) {
                collision = 1;
                break;
            }
        }
        if (collision)
            continue;

        for (int i = 0; i < N; i++) {
            if (memcmp(names[i], my_name, NAME_SIZE) == 0)
                return i;
        }
    }
}

void bogatyr(int in, int out, const unsigned char *song, size_t length)
{
    int rank = discover_names(in, out);
    int owner[256];
    int used[256] = {0};

    for (size_t i = 0; i < length; i++)
        used[song[i]] = 1;

    int k = 0;
    for (int i = 0; i < 256; i++) {
        owner[i] = -1;
        if (used[i]) {
            owner[i] = k % N;
            k++;
        }
    }

    struct message msg = {0};
    if (rank == 0)
        msg.type = SING;
    else
        read_all(in, &msg, sizeof(msg));

    while (1) {
        if (msg.type == STOP) {
            if (msg.remaining > 1) {
                msg.remaining--;
                write_all(out, &msg, sizeof(msg));
            }
            break;
        }

        if (msg.pos < length && owner[song[msg.pos]] == rank) {
            write_all(STDOUT_FILENO, song + msg.pos, 1);
            msg.pos++;
        }

        if (msg.pos == length) {
            msg.type = STOP;
            msg.remaining = N - 1;
            write_all(out, &msg, sizeof(msg));
            break;
        }

        write_all(out, &msg, sizeof(msg));
        read_all(in, &msg, sizeof(msg));
    }
}

int main(void)
{
    // Replace this example with the song. sizeof also counts embedded zero bytes.
    const unsigned char song[] = "TAJSHBDJABSJTHBAJSHDBAJB\n";
    int fds[N][2];

    for (int i = 0; i < N; i++) {
        if (pipe(fds[i]) < 0) {
            perror("pipe");
            for (int j = 0; j < i; j++) {
                close(fds[j][0]);
                close(fds[j][1]);
            }
            return 1;
        }
    }

    int children = 0;
    int result = 0;
    for (int i = 0; i < N; i++) {
        pid_t fk = fork();
        if (fk < 0) {
            perror("fork");
            result = 1;
            break;
        }
        if (fk == 0) {
            int in = fds[(i + N - 1) % N][0];
            int out = fds[i][1];
            for (int j = 0; j < N; j++) {
                if (fds[j][0] != in)
                    close(fds[j][0]);
                if (fds[j][1] != out)
                    close(fds[j][1]);
            }
            bogatyr(in, out, song, sizeof(song) - 1);
            close(in);
            close(out);
            _exit(0);
        }
        children++;
    }

    // World only closes its descriptors and waits.
    for (int i = 0; i < N; i++) {
        close(fds[i][0]);
        close(fds[i][1]);
    }
    for (int i = 0; i < children; i++) {
        int st;
        pid_t waited;
        do {
            waited = wait(&st);
        } while (waited < 0 && errno == EINTR);
        if (waited < 0) {
            perror("wait");
            return 1;
        }
        if (!WIFEXITED(st) || WEXITSTATUS(st) != 0)
            result = 1;
    }
    return result;
}
