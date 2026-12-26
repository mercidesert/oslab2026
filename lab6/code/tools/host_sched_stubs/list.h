#ifndef HOST_LIST_H
#define HOST_LIST_H
typedef struct list_entry { struct list_entry *prev, *next; } list_entry_t;
static inline void list_init(list_entry_t *e) { e->prev = e->next = e; }
static inline bool list_empty(list_entry_t *e) { return e->next == e; }
static inline list_entry_t *list_next(list_entry_t *e) { return e->next; }
static inline void list_add_before(list_entry_t *at, list_entry_t *e) {
    e->prev = at->prev; e->next = at; at->prev->next = e; at->prev = e;
}
static inline void list_del_init(list_entry_t *e) {
    e->prev->next = e->next; e->next->prev = e->prev; list_init(e);
}
#endif
