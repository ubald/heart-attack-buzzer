#pragma once

typedef void (*ring_cb_t)(void);

// Watches RING_GPIO and calls onRing from its own task once per ring.
void ringStart(ring_cb_t onRing);
