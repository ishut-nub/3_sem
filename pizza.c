#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define PIZZA "pizza"

typedef struct {
    pthread_mutex_t mutex;
    pthread_cond_t plate_available;
    pthread_cond_t warehouse_not_full;
    pthread_cond_t warehouse_not_empty;
    int free_plates;
    char (*warehouse)[sizeof PIZZA];
    int capacity, head, tail, count;
    int total, assigned, processed;
} Monitor;

static void *cook(void *arg)
{
    Monitor *m = arg;

    for (;;) {
        pthread_mutex_lock(&m->mutex);
        while (m->free_plates == 0 && m->assigned < m->total)
            pthread_cond_wait(&m->plate_available, &m->mutex);

        if (m->assigned == m->total) {
            pthread_mutex_unlock(&m->mutex);
            return NULL;
        }

        m->free_plates--;
        m->assigned++;
        pthread_mutex_unlock(&m->mutex);

        char pizza[sizeof PIZZA] = {0};
        for (size_t i = 0; i < sizeof pizza - 1; i++) {
            sleep(1);
            pizza[i] = PIZZA[i];
        }

        pthread_mutex_lock(&m->mutex);
        while (m->count == m->capacity)
            pthread_cond_wait(&m->warehouse_not_full, &m->mutex);

        memcpy(m->warehouse[m->tail], pizza, sizeof pizza);
        m->tail = (m->tail + 1) % m->capacity;
        m->count++;
        m->free_plates++;
        pthread_cond_broadcast(&m->plate_available);
        pthread_cond_signal(&m->warehouse_not_empty);
        pthread_mutex_unlock(&m->mutex);
    }
}

static void *courier(void *arg)
{
    Monitor *m = arg;

    for (;;) {
        pthread_mutex_lock(&m->mutex);
        while (m->count == 0 && m->processed < m->total)
            pthread_cond_wait(&m->warehouse_not_empty, &m->mutex);

        if (m->processed == m->total) {
            pthread_mutex_unlock(&m->mutex);
            return NULL;
        }

        char pizza[sizeof PIZZA];
        memcpy(pizza, m->warehouse[m->head], sizeof pizza);
        m->head = (m->head + 1) % m->capacity;
        m->count--;
        pthread_cond_signal(&m->warehouse_not_full);
        pthread_mutex_unlock(&m->mutex);

        sleep(1);
        if (strcmp(pizza, PIZZA) == 0)
            sleep(1);
        else
            printf("Испорченная пицца выброшена\n");

        pthread_mutex_lock(&m->mutex);
        m->processed++;
        if (m->processed == m->total)
            pthread_cond_broadcast(&m->warehouse_not_empty);
        pthread_mutex_unlock(&m->mutex);
    }
}

int main(int argc, char *argv[])
{
    if (argc != 6) {
        printf("Использование: %s P W S K N\n", argv[0]);
        return EXIT_FAILURE;
    }

    int args[5];
    for (int i = 0; i < 5; i++) {
        char *end;
        errno = 0;
        long value = strtol(argv[i + 1], &end, 10);
        if (errno || *end != '\0' || value <= 0 || value > INT_MAX) {
            printf("Все параметры должны быть положительными целыми числами\n");
            return EXIT_FAILURE;
        }
        args[i] = (int)value;
    }

    int P = args[0], W = args[1], S = args[2], K = args[3], N = args[4];
    Monitor m = {
        .mutex = PTHREAD_MUTEX_INITIALIZER,
        .plate_available = PTHREAD_COND_INITIALIZER,
        .warehouse_not_full = PTHREAD_COND_INITIALIZER,
        .warehouse_not_empty = PTHREAD_COND_INITIALIZER,
        .free_plates = W,
        .capacity = S,
        .total = N,
    };

    size_t thread_count = (size_t)P + K;
    pthread_t *threads = calloc(thread_count, sizeof *threads);
    m.warehouse = calloc(S, sizeof *m.warehouse);
    if (!threads || !m.warehouse) {
        perror("calloc");
        return EXIT_FAILURE;
    }

    for (size_t i = 0; i < thread_count; i++) {
        int err = pthread_create(&threads[i], NULL, i < (size_t)P ? cook : courier, &m);
        if (err) {
            perror("pthread_create fail");
            exit(EXIT_FAILURE);
        }
    }
    for (size_t i = 0; i < thread_count; i++)
        pthread_join(threads[i], NULL);

    printf("Приготовлено: %d, обработано: %d\n", m.assigned, m.processed);

    free(threads);
    free(m.warehouse);
    pthread_cond_destroy(&m.plate_available);
    pthread_cond_destroy(&m.warehouse_not_full);
    pthread_cond_destroy(&m.warehouse_not_empty);
    pthread_mutex_destroy(&m.mutex);
    return EXIT_SUCCESS;
}
