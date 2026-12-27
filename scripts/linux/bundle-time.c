/* flatpak build-export honors --timestamp, but OSTree 2024.5 timestamps
 * the enclosing static delta with its own clock. Use the embedded commit
 * time on our unsigned bundle before calculating the package checksum. */
#include <glib.h>
#include <stdio.h>

/* OSTREE_STATIC_DELTA_SUPERBLOCK_FORMAT in ostree-repo-static-delta-private.h.
 * Both timestamps are uint64 in big-endian byte order. */
#define COMMIT "(a{sv}aya(say)sstayay)"
#define DELTA "(a{sv}tayay" COMMIT "aya(uayttay)a(yaytt))"

static int fail(const GError *error)
{
    fprintf(stderr, "%s\n", error->message);
    return 1;
}

int main(int argc, char **argv)
{
    if (argc != 4)
        return 2;
    g_autoptr(GError) error = NULL;
    guint64 epoch;
    if (!g_ascii_string_to_unsigned(argv[3], 10, 0, G_MAXUINT32, &epoch, &error))
        return fail(error);
    g_autoptr(GMappedFile) input = g_mapped_file_new(argv[1], FALSE, &error);
    if (!input)
        return fail(error);
    g_autoptr(GBytes) bytes = g_mapped_file_get_bytes(input);
    g_autoptr(GVariant) delta = g_variant_ref_sink(g_variant_new_from_bytes(G_VARIANT_TYPE(DELTA), bytes, FALSE));
    if (!g_variant_is_normal_form(delta)) {
        fputs("Expected a normal unsigned OSTree static delta.\n", stderr);
        return 1;
    }
    g_autoptr(GVariant) commit = g_variant_get_child_value(delta, 4);
    g_autoptr(GVariant) timestamp = g_variant_get_child_value(commit, 5);
    if (GUINT64_FROM_BE(g_variant_get_uint64(timestamp)) != epoch) {
        fputs("Flatpak commit time differs from SOURCE_DATE_EPOCH.\n", stderr);
        return 1;
    }

    /* Rebuild only the outer tuple. Its commit and all parts stay intact. */
    GVariantBuilder builder;
    g_variant_builder_init(&builder, G_VARIANT_TYPE(DELTA));
    for (gsize i = 0; i < g_variant_n_children(delta); i++) {
        g_autoptr(GVariant) child = i == 1 ? g_variant_ref(timestamp) : g_variant_get_child_value(delta, i);
        g_variant_builder_add_value(&builder, child);
    }
    g_autoptr(GVariant) result = g_variant_ref_sink(g_variant_builder_end(&builder));
    if (!g_file_set_contents(argv[2], g_variant_get_data(result), g_variant_get_size(result), &error))
        return fail(error);
    return 0;
}
