execute_process(COMMAND "${PROGRAM}" ${MODE} "${INPUT}" "${OUTPUT}" RESULT_VARIABLE result)
if(NOT result STREQUAL "0")
    message(FATAL_ERROR "review_tests ${MODE} saiu com ${result}")
endif()
# O Git pode ter trocado o fim de linha do arquivo esperado.
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files --ignore-eol "${OUTPUT}" "${EXPECTED}" RESULT_VARIABLE result)
if(NOT result STREQUAL "0")
    message(FATAL_ERROR "Saida diferente de ${EXPECTED}. Veja ${OUTPUT}")
endif()
