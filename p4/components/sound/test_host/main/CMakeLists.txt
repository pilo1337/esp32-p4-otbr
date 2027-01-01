idf_component_register(SRCS "test_rtttl.c" "test_sound_request.c" "test_aweight.c"
                       REQUIRES sound unity
                       WHOLE_ARCHIVE)
target_link_libraries(${COMPONENT_LIB} PRIVATE m)
