
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>

int *buffer;
int Q, iters;
int head = 0, tail = 0, count, max_count, closed = 0;
unsigned long long producer_sum, consumer_sum;

pthread_mutex_t mutex;
pthread_cond_t not_empty; // для consumer
pthread_cond_t not_full; // для producer

void *producer()
{
    for (int i = 0; i < iters; i++) {
        pthread_mutex_lock(&mutex);
        while (count == Q)
            pthread_cond_wait(&not_full, &mutex);

        int value = 1 + rand() % 1000;
        buffer[tail] = value;
        tail = (tail + 1) % Q;
        count++;
        if (count > max_count)
            max_count = count;
        producer_sum += value;

        pthread_cond_signal(&not_empty);
        pthread_mutex_unlock(&mutex);
    }
    return NULL;
}

void *consumer()
{
    while (1) {
        pthread_mutex_lock(&mutex);
        while (count == 0 && !closed)
            pthread_cond_wait(&not_empty, &mutex);

        if (count == 0) {
            pthread_mutex_unlock(&mutex);
            break;
        }

        consumer_sum += buffer[head];
        head = (head + 1) % Q;
        count--;

        pthread_cond_signal(&not_full);
        pthread_mutex_unlock(&mutex);
    }
    return NULL;
}

int main(int argc, char *argv[])
{
    if (argc != 5) {
        perror("Usage: %s P C Q iters\n");
        return 1;
    }

    int P = atoi(argv[1]);
    int C = atoi(argv[2]);
    Q = atoi(argv[3]);
    iters = atoi(argv[4]);

    buffer = malloc((size_t)Q * sizeof(*buffer));
    pthread_t *threads = malloc(((size_t)P + C) * sizeof(*threads));

    srand((unsigned int)time(NULL)); //или srand((unsigned int)getpid());

    for (int i = 0; i < C; i++) {
        if (pthread_create(&threads[i], NULL, consumer, NULL) != 0) {
            perror("pthread consumer fail\n");
            return 1;
        }
    }

    for (int i = 0; i < P; i++) {
        if (pthread_create(&threads[(size_t)C + i], NULL, producer, NULL) != 0) {
            perror("pthread_create failed\n");
            return 1;
        }
    }

    for (int i = 0; i < P; i++)
        pthread_join(threads[(size_t)C + i], NULL);

    pthread_mutex_lock(&mutex);
    closed = 1;
    pthread_cond_broadcast(&not_empty);
    pthread_mutex_unlock(&mutex);

    for (int i = 0; i < C; i++)
        pthread_join(threads[i], NULL);

    printf("producer_sum = %llu\n", producer_sum);
    printf("consumer_sum = %llu\n", consumer_sum);
    printf("max_count = %d\n", max_count);
    printf("sums_equal = %s\n", producer_sum == consumer_sum ? "yes" : "no");

    free(buffer);
    free(threads);
    pthread_cond_destroy(&not_empty);
    pthread_cond_destroy(&not_full);
    pthread_mutex_destroy(&mutex);
    return producer_sum != consumer_sum;
}
