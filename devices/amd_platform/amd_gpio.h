#ifndef CROS_BOX_AMD_GPIO_H
#define CROS_BOX_AMD_GPIO_H
#include <stdbool.h>
#include <stdint.h>
#define AMD_GPIO_PINS 145
struct amd_gpio {
    uint32_t pins[AMD_GPIO_PINS], master;
    bool inputs[AMD_GPIO_PINS], irq_level;
    void (*irq)(void *,bool);
    void *context;
};
void amd_gpio_init(struct amd_gpio *,void (*)(void *,bool),void *);
bool amd_gpio_input(struct amd_gpio *,unsigned,bool);
bool amd_gpio_read(struct amd_gpio *,unsigned,unsigned,uint64_t *);
bool amd_gpio_write(struct amd_gpio *,unsigned,unsigned,uint64_t);
#endif
