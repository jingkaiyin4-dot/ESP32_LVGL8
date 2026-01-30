SET(SOURCES screens/ui_Screen1.c
    screens/ui_Screen2.c
    ui.c
    components/ui_comp_hook.c
    ui_helpers.c
    images/ui_img_1861105049.c
    images/ui_img_77132468.c)

add_library(ui ${SOURCES})
