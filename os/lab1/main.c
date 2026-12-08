
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>

#define EVENT_COUNT 10

typedef struct {
    int id;
    char message[128];
} Event;

typedef struct {
    pthread_mutex_t mutex;
    pthread_cond_t condition;

    int ready;
    int stopping;

    void *data;
} Monitor;

static Monitor monitor = {
    .mutex = PTHREAD_MUTEX_INITIALIZER,
    .condition = PTHREAD_COND_INITIALIZER,
    .ready = 0,
    .stopping = 0,
    .data = NULL
};

/*
 * Provider thread.  
 */
void *producer(void *arg)
{
    Monitor *m = (Monitor *)arg;

    for (int i = 1; i <= EVENT_COUNT; ++i) {

        sleep(1);

        Event *event = malloc(sizeof(Event));

        if (event == NULL) {
            fprintf(stderr, "Cannot allocate event\n");
            break;
        }

        event->id = i;
        snprintf(event->message, sizeof(event->message),
                 "Adventure event #%d", i);

        pthread_mutex_lock(&m->mutex);

        while (m->ready && !m->stopping) {
            pthread_cond_wait(&m->condition, &m->mutex);
        }

        if (m->stopping) {
            pthread_mutex_unlock(&m->mutex);
            free(event);
            break;
        }

        m->data = event;
        m->ready = 1;

        printf("[PRODUCER] Event %d sent: %s\n",
               event->id, event->message);
        fflush(stdout);

        pthread_cond_signal(&m->condition);

        pthread_mutex_unlock(&m->mutex);
    }

    pthread_mutex_lock(&m->mutex);

    m->stopping = 1;
    pthread_cond_broadcast(&m->condition);

    pthread_mutex_unlock(&m->mutex);

    return NULL;
}

void *consumer(void *arg)
{
    Monitor *m = (Monitor *)arg;

    while (1) {

        pthread_mutex_lock(&m->mutex);

        while (!m->ready && !m->stopping) {
            pthread_cond_wait(&m->condition, &m->mutex);
        }
        
        if (!m->ready && m->stopping) {
            pthread_mutex_unlock(&m->mutex);
            break;
        }

        Event *event = (Event *)m->data;

        m->data = NULL;
        m->ready = 0;

        printf("[CONSUMER] Event %d received: %s\n",
               event->id, event->message);
        fflush(stdout);

        pthread_cond_signal(&m->condition);

        pthread_mutex_unlock(&m->mutex);

        free(event);
    }

    return NULL;
}

int main(void)
{
    pthread_t producer_thread;
    pthread_t consumer_thread;

    printf("Starting monitor demonstration...\n\n");

    if (pthread_create(&consumer_thread, NULL,
                       consumer, &monitor) != 0) {
        fprintf(stderr, "Cannot create consumer thread\n");
        return 1;
    }

    if (pthread_create(&producer_thread, NULL,
                       producer, &monitor) != 0) {
        fprintf(stderr, "Cannot create producer thread\n");

        pthread_mutex_lock(&monitor.mutex);
        monitor.stopping = 1;
        pthread_cond_broadcast(&monitor.condition);
        pthread_mutex_unlock(&monitor.mutex);

        pthread_join(consumer_thread, NULL);
        return 1;
    }

    pthread_join(producer_thread, NULL);
    pthread_join(consumer_thread, NULL);

    pthread_cond_destroy(&monitor.condition);
    pthread_mutex_destroy(&monitor.mutex);

    printf("\nAll events have been processed.\n");

    return 0;
}

