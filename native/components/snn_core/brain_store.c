/* Crash-resistant, independently namespaced CAPB v1 file store.
 * No global state, dynamic memory, ESP-IDF startup/Flash erases.
 * Uses standard VFS/POSIX rename and fsync. Filesystem mount remains
 * outside this module and MUST be gated by the real partition profile.
 */
#define _POSIX_C_SOURCE 200809L
#include "brain_store.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { PATH_CAPACITY = 320 };
typedef enum { READ_IO = -1, READ_MISSING = 0, READ_VALID = 1,
               READ_CORRUPT = 2 } read_status_t;

static const char *const pet_names[MEDVE_BRAIN_PET_COUNT] = {
    [MEDVE_BRAIN_PIP]="pip", [MEDVE_BRAIN_RYSKA]="ryska",
    [MEDVE_BRAIN_KARAMELKA]="cachorro", [MEDVE_BRAIN_CAPI]="capi",
    [MEDVE_BRAIN_ELEFANTE]="elefante", [MEDVE_BRAIN_PATO]="pato",
    [MEDVE_BRAIN_POLVO]="polvo", [MEDVE_BRAIN_CALOPSITA]="calopsita",
    [MEDVE_BRAIN_GATO]="gato", [MEDVE_BRAIN_ET]="et",
    [MEDVE_BRAIN_SAPINHO]="sapinho", [MEDVE_BRAIN_GIRAFA]="girafa",
    [MEDVE_BRAIN_BJORNI]="bjorni", [MEDVE_BRAIN_FENNEC]="fennec",
};

const char *medve_brain_pet_name(medve_brain_pet_t pet)
{
    return (unsigned)pet<MEDVE_BRAIN_PET_COUNT ? pet_names[pet] : NULL;
}

bool medve_brain_pet_find(const char *id, medve_brain_pet_t *out)
{
    if (!id || !out) return false;
    for (unsigned i=0;i<MEDVE_BRAIN_PET_COUNT;++i)
        if (pet_names[i] && !strcmp(id,pet_names[i])) {
            *out=(medve_brain_pet_t)i;
            return true;
        }
    return false;
}

static bool paths(const char *root, medve_brain_pet_t pet,
                  const char *suffix, char *out, size_t size)
{
    const char *pet_name=medve_brain_pet_name(pet);
    if (!root || !root[0] || !suffix || !pet_name) return false;
    const int n = snprintf(out, size, "%s/%s/%s",
                           root, pet_name, suffix);
    return n > 0 && (size_t)n < size;
}

static bool directory_ready(const char *root, medve_brain_pet_t pet)
{
    char filename[PATH_CAPACITY];
    if (!paths(root, pet, ".", filename, sizeof(filename))) return false;
    struct stat status;
    return stat(filename, &status) == 0 && S_ISDIR(status.st_mode);
}

/* Exact expected record size; reject trailing bytes and short reads.
 * errno distinguishes missing record from an inaccessible directory. */
static read_status_t read_record(const char *filename, uint8_t *data,
                                 size_t capacity)
{
    if (!data || capacity < MEDVE_BRAIN_WIRE_BYTES) return READ_IO;
    FILE *stream = fopen(filename, "rb");
    if (!stream) return errno == ENOENT ? READ_MISSING : READ_IO;

    const size_t count = fread(data, 1, MEDVE_BRAIN_WIRE_BYTES, stream);
    const int extra = fgetc(stream);
    const bool io_error = ferror(stream) != 0;
    const bool close_error = fclose(stream) != 0;
    if (io_error || close_error) return READ_IO;
    if (count != MEDVE_BRAIN_WIRE_BYTES || extra != EOF)
        return READ_CORRUPT;
    medve_brain_view_t view;
    return medve_brain_decode(data, count, &view) ?
           READ_VALID : READ_CORRUPT;
}

medve_brain_load_result_t medve_brain_store_load(
    const char *root, medve_brain_pet_t pet,
    uint8_t *destination, size_t destination_bytes,
    uint8_t *scratch, size_t scratch_bytes)
{
    char primary[PATH_CAPACITY], backup[PATH_CAPACITY];
    if (!destination || !scratch || destination == scratch ||
        destination_bytes < MEDVE_BRAIN_WIRE_BYTES ||
        scratch_bytes < MEDVE_BRAIN_WIRE_BYTES ||
        !directory_ready(root, pet) ||
        !paths(root, pet, "brain.bin", primary, sizeof(primary)) ||
        !paths(root, pet, "brain.bak", backup, sizeof(backup)))
        return MEDVE_BRAIN_LOAD_IO_ERROR;

    read_status_t a = read_record(primary, scratch, scratch_bytes);
    if (a == READ_VALID) {
        memcpy(destination, scratch, MEDVE_BRAIN_WIRE_BYTES);
        return MEDVE_BRAIN_LOAD_PRIMARY;
    }
    const read_status_t b = read_record(backup, scratch, scratch_bytes);
    if (b == READ_VALID) {
        memcpy(destination, scratch, MEDVE_BRAIN_WIRE_BYTES);
        return MEDVE_BRAIN_LOAD_BACKUP;
    }
    if (a == READ_IO || b == READ_IO) return MEDVE_BRAIN_LOAD_IO_ERROR;
    return (a == READ_MISSING && b == READ_MISSING) ?
           MEDVE_BRAIN_LOAD_EMPTY : MEDVE_BRAIN_LOAD_CORRUPT;
}

static bool durable_file(const char *filename,
                         const uint8_t *data, size_t length)
{
    FILE *stream = fopen(filename, "wb");
    if (!stream) return false;
    const bool wrote = fwrite(data, 1, length, stream) == length;
    const bool synced = wrote && fflush(stream) == 0 &&
                        fsync(fileno(stream)) == 0;
    const bool closed = fclose(stream) == 0;
    return synced && closed;
}

bool medve_brain_store_save(
    const char *root, medve_brain_pet_t pet,
    const uint8_t *payload, size_t length,
    uint8_t *scratch, size_t scratch_bytes)
{
    medve_brain_view_t verified;
    if (!payload || !scratch || payload == scratch ||
        length != MEDVE_BRAIN_WIRE_BYTES ||
        scratch_bytes < MEDVE_BRAIN_WIRE_BYTES ||
        !medve_brain_decode(payload, length, &verified) ||
        !directory_ready(root, pet)) return false;

    char main[PATH_CAPACITY], backup[PATH_CAPACITY],
         stage[PATH_CAPACITY], backup_stage[PATH_CAPACITY];
    if (!paths(root, pet, "brain.bin", main, sizeof(main)) ||
        !paths(root, pet, "brain.bak", backup, sizeof(backup)) ||
        !paths(root, pet, "brain.tmp", stage, sizeof(stage)) ||
        !paths(root, pet, "brain.bak.tmp", backup_stage,
               sizeof(backup_stage))) return false;

    const read_status_t prior = read_record(main, scratch, scratch_bytes);
    if (prior == READ_IO || prior == READ_CORRUPT) return false;
    const read_status_t reserve = read_record(backup, scratch, scratch_bytes);
    if (reserve == READ_IO || reserve == READ_CORRUPT ||
        (prior == READ_MISSING && reserve == READ_VALID)) return false;

    if (!durable_file(stage, payload, length)) return false;
    if (read_record(stage, scratch, scratch_bytes) != READ_VALID)
        return false;
    if (prior == READ_VALID) {
        if (read_record(main, scratch, scratch_bytes) != READ_VALID)
            return false;
        if (!durable_file(backup_stage, scratch, length)) return false;
        if (read_record(backup_stage, scratch, scratch_bytes) != READ_VALID)
            return false;
        if (rename(backup_stage, backup) != 0) return false;
    }
    /* The old main (and independently verified backup) remain usable
       if power fails before the final same-directory rename. */
    return rename(stage, main) == 0;
}
