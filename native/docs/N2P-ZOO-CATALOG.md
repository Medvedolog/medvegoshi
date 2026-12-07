# N2P: Native Zoo catalogue for ES3C28P

The LVGL 9 HOME menu now contains **Мои зверята**. It opens a scrollable,
touch-enabled catalogue of all 14 original MedveGoshi Zoo identities.
Stable Portuguese IDs and Russian display names match the nine original
`zoo/registry.py` builtins, followed in the original order by the five
bundled manifests (Pip, Girafa, Bjorni, Ryska, Fennec).

Only **Pip** is playable in the native build: tapping his row opens the
existing native face/care screen; Back from Pip returns to the Zoo.
Tapping the other 13 entries opens an information page clearly saying
that their game is not yet ported. It does NOT silently swap pets, delete
saves, interpret Python modules or simulate a fictional character.

`native/components/zoo_core/` is a pure C identity catalogue with
no device dependencies. `native/main/zoo_ui.c` owns the LVGL screens
in the single GUI task. No flash writes occur during Zoo navigation.
`native/tools/test_zoo_catalog_sync.py` automatically rejects
divergent IDs and names, while `native/tests/test_zoo_catalog.c`
checks order, uniqueness, reserved IDs and the playable status.
The CI builds both the regular diagnostic partition profile and the
fresh-storage profile; new code does not introduce any migration.

**Still missing:** genuine C ports for the other 13 animals, their
graphics, independent save slots, real ESP32-S3 display/touch testing,
and a flash-ready fresh-layout installer. All are separate milestones.
