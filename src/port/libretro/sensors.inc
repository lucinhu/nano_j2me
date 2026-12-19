/* The frontend owns the sensor callbacks. The VM reads a coherent copy of
 * the most recent frame, even when a MIDlet samples from a listener thread. */
static const struct lr_sensor_spec {
    enum retro_sensor_action enable, disable;
    unsigned first, axes;
    const char *url, *quantity, *unit;
    double scale;
} lr_sensors[] = {
    { RETRO_SENSOR_ACCELEROMETER_ENABLE, RETRO_SENSOR_ACCELEROMETER_DISABLE,
      RETRO_SENSOR_ACCELEROMETER_X, 3, "sensor:acceleration;context=user;model=libretro",
      "acceleration", "m/s^2", 9.80665 },
    { RETRO_SENSOR_GYROSCOPE_ENABLE, RETRO_SENSOR_GYROSCOPE_DISABLE,
      RETRO_SENSOR_GYROSCOPE_X, 3, "sensor:angular_velocity;context=user;model=libretro",
      "angular_velocity", "rad/s", 1.0 },
    { RETRO_SENSOR_ILLUMINANCE_ENABLE, RETRO_SENSOR_ILLUMINANCE_DISABLE,
      RETRO_SENSOR_ILLUMINANCE, 1, "sensor:luminance;context=ambient;model=libretro",
      "luminance", "lux", 1.0 }
};

static int lr_sensor_list(void *ud, nj_sensor_desc *out, int max)
{
    static const char *const axes[] = {"axis_x", "axis_y", "axis_z"};
    nj_lr *s = (nj_lr *)ud;
    int n = 0;
    for (unsigned i = 0; i < LR_SENSORS && n < max; ++i) {
        const struct lr_sensor_spec *spec = &lr_sensors[i];
        if (!(s->sensor_mask & (1u << i))) continue;
        nj_sensor_desc *desc = out ? &out[n] : NULL;
        ++n;
        if (!desc) continue;
        memset(desc, 0, sizeof *desc);
        desc->quantity = spec->quantity;
        desc->url = spec->url;
        desc->context = spec->axes == 1 ? "ambient" : "user";
        desc->model = "libretro";
        desc->max_rate_hz = 60;
        desc->channels = (int)spec->axes;
        for (unsigned k = 0; k < spec->axes; ++k) {
            desc->channel_names[k] = spec->axes == 1 ? spec->quantity : axes[k];
            desc->units[k] = spec->unit;
        }
    }
    return n;
}

static void *lr_sensor_open(void *ud, const char *url, nj_u4 period_ms)
{
    nj_lr *s = (nj_lr *)ud;
    (void)period_ms;
    for (unsigned i = 0; url && i < LR_SENSORS; ++i)
        if ((s->sensor_mask & (1u << i)) && !strcmp(url, lr_sensors[i].url))
            return (void *)(uintptr_t)(i + 1);
    return NULL;
}

static int lr_sensor_read(void *ud, void *handle, double *values, int max)
{
    nj_lr *s = (nj_lr *)ud;
    uintptr_t i = (uintptr_t)handle - 1;
    if (i >= LR_SENSORS || !values || max <= 0 || !(s->sensor_mask & (1u << i))) return -1;
    int n = (int)lr_sensors[i].axes;
    if (n > max) n = max;
    lr_mutex_lock(&s->lock);
    if (s->sensor_valid & (1u << i))
        memcpy(values, s->sensor_sample[i], (size_t)n * sizeof *values);
    else n = 0;
    lr_mutex_unlock(&s->lock);
    return n;
}

static void lr_sensor_close(void *ud, void *handle)
{
    /* Handles are indices into the shared session, not owned allocations. */
    (void)ud;
    (void)handle;
}

static void lr_sensor_poll(nj_lr *s)
{
    if (!s->sensor_mask) return;
    double sample[LR_SENSORS][3] = {{0}};
    unsigned valid = s->sensor_mask;
    for (unsigned i = 0; i < LR_SENSORS; ++i) {
        if (!(s->sensor_mask & (1u << i))) continue;
        const struct lr_sensor_spec *spec = &lr_sensors[i];
        for (unsigned k = 0; k < spec->axes; ++k) {
            double v = s->sensors.get_sensor_input(0, spec->first + k);
            if (!isfinite(v)) valid &= ~(1u << i);
            sample[i][k] = v * spec->scale;
        }
    }
    lr_mutex_lock(&s->lock);
    memcpy(s->sensor_sample, sample, sizeof sample);
    s->sensor_valid = valid;
    lr_mutex_unlock(&s->lock);
}

static void lr_sensor_init(nj_lr *s)
{
    if (s->deterministic || !s->environ_cb ||
        strcmp(lr_option(s, "nano_j2me_sensors", "disabled"), "enabled") ||
        !s->environ_cb(RETRO_ENVIRONMENT_GET_SENSOR_INTERFACE, &s->sensors) ||
        !s->sensors.set_sensor_state || !s->sensors.get_sensor_input) return;
    for (unsigned i = 0; i < LR_SENSORS; ++i) {
        if (lr_sensors[i].axes <= NJ_SENSOR_MAX_CHANNELS &&
            s->sensors.set_sensor_state(0, lr_sensors[i].enable, 60))
            s->sensor_mask |= 1u << i;
    }
    if (!s->sensor_mask) return;
    s->port.sensor_list = lr_sensor_list;
    s->port.sensor_open = lr_sensor_open;
    s->port.sensor_read = lr_sensor_read;
    s->port.sensor_close = lr_sensor_close;
    lr_sensor_poll(s);
}

static void lr_sensor_release(nj_lr *s)
{
    for (unsigned i = 0; i < LR_SENSORS; ++i)
        if (s->sensor_mask & (1u << i))
            s->sensors.set_sensor_state(0, lr_sensors[i].disable, 0);
    s->sensor_mask = s->sensor_valid = 0;
    memset(&s->sensors, 0, sizeof s->sensors);
}
