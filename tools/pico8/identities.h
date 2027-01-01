/* Only included by the host probes, after the runtime declarations. */
typedef struct { const char *name; Val *slot; } P8Binding;
typedef struct { P8Fn fn; unsigned ordinal; const char *const *names; } P8Identity;
extern P8Binding p8_bindings[];
extern const P8Identity p8_identities[];
