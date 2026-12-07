# Native C sources from the already-vendored MIT Pip-KeyPet upstream.
# No MicroPython user-module glue. pet/face/voice compile independently
# and can be consumed by a future LVGL Pip page.
set(PIP_SRC "${CMAKE_CURRENT_LIST_DIR}/../../../zoo/upstream/pip/ui")
idf_component_register(
    SRCS "${PIP_SRC}/pet.c"
         "${PIP_SRC}/face.c"
         "${PIP_SRC}/voice.c"
         "${PIP_SRC}/maze.c"
         "pip_maze_native.c"
         "pip_mood_native.c"
         "pip_care_native.c"
         "pip_save.c"
         "pip_slots.c"
         "pip_store.c"
    INCLUDE_DIRS "${PIP_SRC}" "."
)
