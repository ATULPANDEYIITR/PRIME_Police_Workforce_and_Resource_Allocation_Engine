if(NOT DEFINED PRIME_EXECUTABLE OR NOT DEFINED SOURCE_DIRECTORY OR NOT DEFINED TEST_OUTPUT_DIRECTORY)
    message(FATAL_ERROR "PRIME_EXECUTABLE, SOURCE_DIRECTORY, and TEST_OUTPUT_DIRECTORY are required")
endif()

file(MAKE_DIRECTORY "${TEST_OUTPUT_DIRECTORY}")
set(ALLOCATIONS "${TEST_OUTPUT_DIRECTORY}/allocation.csv")
set(UNFILLED "${TEST_OUTPUT_DIRECTORY}/unfilled.csv")
file(REMOVE "${ALLOCATIONS}" "${UNFILLED}")

execute_process(
    COMMAND "${PRIME_EXECUTABLE}" validate
        --officers "${SOURCE_DIRECTORY}/data/sample_officers.csv"
        --demand "${SOURCE_DIRECTORY}/data/sample_demand.csv"
    RESULT_VARIABLE VALIDATE_RESULT
    OUTPUT_VARIABLE VALIDATE_OUTPUT
    ERROR_VARIABLE VALIDATE_ERROR)
if(NOT VALIDATE_RESULT EQUAL 0)
    message(FATAL_ERROR "PRIME validation command failed: ${VALIDATE_ERROR}")
endif()
if(NOT VALIDATE_OUTPUT MATCHES "Input valid: 6 officers and 4 demand rows")
    message(FATAL_ERROR "PRIME validation output was unexpected: ${VALIDATE_OUTPUT}")
endif()

execute_process(
    COMMAND "${PRIME_EXECUTABLE}" allocate
        --officers "${SOURCE_DIRECTORY}/data/sample_officers.csv"
        --demand "${SOURCE_DIRECTORY}/data/sample_demand.csv"
        --output "${ALLOCATIONS}"
        --unfilled-output "${UNFILLED}"
        --minimum-rest-hours 0
    RESULT_VARIABLE ALLOCATE_RESULT
    OUTPUT_VARIABLE ALLOCATE_OUTPUT
    ERROR_VARIABLE ALLOCATE_ERROR)
if(NOT ALLOCATE_RESULT EQUAL 0)
    message(FATAL_ERROR "PRIME allocation command failed: ${ALLOCATE_ERROR}")
endif()
if(NOT ALLOCATE_OUTPUT MATCHES "5 officers assigned; 0 demand slots unfilled")
    message(FATAL_ERROR "PRIME allocation output was unexpected: ${ALLOCATE_OUTPUT}")
endif()
if(NOT EXISTS "${ALLOCATIONS}" OR NOT EXISTS "${UNFILLED}")
    message(FATAL_ERROR "PRIME did not create both output reports")
endif()

file(STRINGS "${ALLOCATIONS}" ALLOCATION_HEADER LIMIT_COUNT 1)
if(NOT ALLOCATION_HEADER MATCHES "^shift_id,shift_start,shift_end,officer_id")
    message(FATAL_ERROR "Assignment report is missing the shift timestamp columns")
endif()
file(STRINGS "${UNFILLED}" UNFILLED_HEADER LIMIT_COUNT 1)
if(NOT UNFILLED_HEADER MATCHES "^shift_id,shift_start,shift_end,zone")
    message(FATAL_ERROR "Unfilled report is missing the shift timestamp columns")
endif()

file(STRINGS "${ALLOCATIONS}" ALLOCATION_LINES)
list(LENGTH ALLOCATION_LINES ALLOCATION_LINE_COUNT)
if(NOT ALLOCATION_LINE_COUNT EQUAL 6)
    message(FATAL_ERROR "Expected one header and five assignment rows, got ${ALLOCATION_LINE_COUNT} lines")
endif()
file(STRINGS "${UNFILLED}" UNFILLED_LINES)
list(LENGTH UNFILLED_LINES UNFILLED_LINE_COUNT)
if(NOT UNFILLED_LINE_COUNT EQUAL 1)
    message(FATAL_ERROR "Expected only the unfilled report header, got ${UNFILLED_LINE_COUNT} lines")
endif()

execute_process(
    COMMAND "${PRIME_EXECUTABLE}" allocate
        --officers "${SOURCE_DIRECTORY}/data/sample_officers.csv"
        --demand "${SOURCE_DIRECTORY}/data/sample_demand.csv"
        --output "${ALLOCATIONS}"
        --unfilled-output "${TEST_OUTPUT_DIRECTORY}/unfilled-second.csv"
    RESULT_VARIABLE OVERWRITE_RESULT
    OUTPUT_QUIET
    ERROR_QUIET)
if(OVERWRITE_RESULT EQUAL 0)
    message(FATAL_ERROR "PRIME unexpectedly overwrote an existing allocation report")
endif()

set(INVALID_REST_OUTPUT "${TEST_OUTPUT_DIRECTORY}/invalid-rest.csv")
execute_process(
    COMMAND "${PRIME_EXECUTABLE}" allocate
        --officers "${SOURCE_DIRECTORY}/data/sample_officers.csv"
        --demand "${SOURCE_DIRECTORY}/data/sample_demand.csv"
        --output "${INVALID_REST_OUTPUT}"
        --unfilled-output "${TEST_OUTPUT_DIRECTORY}/invalid-rest-unfilled.csv"
        --minimum-rest-hours -1
    RESULT_VARIABLE INVALID_REST_RESULT
    OUTPUT_QUIET
    ERROR_QUIET)
if(INVALID_REST_RESULT EQUAL 0 OR EXISTS "${INVALID_REST_OUTPUT}")
    message(FATAL_ERROR "PRIME accepted a negative minimum-rest interval")
endif()

set(ALIAS_OUTPUT "${TEST_OUTPUT_DIRECTORY}/alias.csv")
execute_process(
    COMMAND "${PRIME_EXECUTABLE}" allocate
        --officers "${SOURCE_DIRECTORY}/data/sample_officers.csv"
        --demand "${SOURCE_DIRECTORY}/data/sample_demand.csv"
        --output "${ALIAS_OUTPUT}"
        --unfilled-output "${TEST_OUTPUT_DIRECTORY}/./alias.csv"
    RESULT_VARIABLE ALIAS_RESULT
    OUTPUT_QUIET
    ERROR_QUIET)
if(ALIAS_RESULT EQUAL 0 OR EXISTS "${ALIAS_OUTPUT}")
    message(FATAL_ERROR "PRIME accepted two output paths that normalize to the same file")
endif()

message(STATUS "PRIME CLI validation, allocation, report contents, overwrite, and path-alias guards passed")
