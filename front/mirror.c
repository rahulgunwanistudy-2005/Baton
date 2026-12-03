#include "mirror.h"

#include "os.h"

void mirror_init(struct mirror *m)
{
    os_mutex_init(&m->lock);
    os_cond_init(&m->filled);
}

void mirror_open(struct mirror *m)
{
    pthread_mutex_lock(&m->lock);
    m->open = true;
    m->overflowed = false;
    m->head = m->count = 0;
    pthread_mutex_unlock(&m->lock);
}

void mirror_close(struct mirror *m)
{
    pthread_mutex_lock(&m->lock);
    m->open = false;
    pthread_mutex_unlock(&m->lock);
}

void mirror_push(struct mirror *m, const struct mirror_entry *entry)
{
    pthread_mutex_lock(&m->lock);
    if (m->open) {
        if (m->count == MIRROR_CAPACITY) {
            m->overflowed = true;
        } else {
            m->ring[(m->head + m->count++) % MIRROR_CAPACITY] = *entry;
            pthread_cond_signal(&m->filled);
        }
    }
    pthread_mutex_unlock(&m->lock);
}

bool mirror_pop(struct mirror *m, struct mirror_entry *entry, uint64_t timeout_ns)
{
    pthread_mutex_lock(&m->lock);
    if (m->count == 0) {
        os_cond_wait(&m->filled, &m->lock, timeout_ns);
    }
    const bool found = m->count > 0;
    if (found) {
        *entry = m->ring[m->head];
        m->head = (m->head + 1) % MIRROR_CAPACITY;
        m->count--;
    }
    pthread_mutex_unlock(&m->lock);
    return found;
}

bool mirror_overflowed(struct mirror *m)
{
    pthread_mutex_lock(&m->lock);
    const bool overflowed = m->overflowed;
    pthread_mutex_unlock(&m->lock);
    return overflowed;
}
