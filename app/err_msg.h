#ifndef aclspv_cli_err_msg_h
#define aclspv_cli_err_msg_h

#define MSG_CLI_NO_OUT      "missing filename after '-o'"
#define MSG_CLI_UNK_OPT_POS "unknown option '%s' (clang args go after <file>)"
#define MSG_CLI_UNK_OPT     "unknown option '%s'"
#define MSG_CLI_BAD_VAL     "invalid value in '%s'"
#define MSG_CLI_NO_INPUT    "no input file"

#define MSG_CLI_OPEN        "cannot open '%s': %s"
#define MSG_CLI_WRITE       "failed to write '%s'"
#define MSG_CLI_COMPILE_CODE "compilation aborted (code %s)"

#define MSG_ACLSPV_COMPILE_REJECT             "compilation failed"
#define MSG_ACLSPV_COMPILE_CONFIG             "invalid configuration"
#define MSG_ACLSPV_COMPILE_ABORT              "compilation aborted"
#define MSG_ACLSPV_COMPILE_ALLOC_FAILED       "failed to allocate memory"
#define MSG_ACLSPV_COMPILE_INVALID_ADDR_MODEL "invalid addressing model"
#define MSG_ACLSPV_COMPILE_INVALID_MDL_COMBO  "addressing model and memory model cannot be paired"
#define MSG_ACLSPV_COMPILE_ERR_CLANG          "libclang failed"
#define MSG_ACLSPV_COMPILE_ERR_CXIDX          "failed to create libclang index"
#define MSG_ACLSPV_COMPILE_ERR_CXTU           "failed to parse translation unit"
#define MSG_ACLSPV_COMPILE_HOST_PENDING       "a function body is still waiting for a callee no source defines"

#endif
