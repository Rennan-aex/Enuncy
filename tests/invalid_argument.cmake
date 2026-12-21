execute_process(COMMAND "${PROGRAM}" --opcao-invalida RESULT_VARIABLE result)
if(NOT result STREQUAL "2")
    message(FATAL_ERROR "Esperado codigo 2 para argumento invalido, recebido ${result}")
endif()
