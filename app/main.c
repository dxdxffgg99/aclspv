/*
 * Copyright (C) 2026 dalmurii
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This file is part of aclspv.
 *
 * aclspv is free software: you can redistribute it and/or modify it under the
 * terms of the GNU General Public License as published by the Free Software
 * Foundation, either version 3 of the License, or (at your option) any later
 * version.
 *
 * aclspv is distributed in the hope that it will be useful, but WITHOUT ANY
 * WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along
 * with aclspv.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <stdint.h>
#include <inttypes.h>

#include <aclspv.h>
#include <aclspv/diag.h>

#include "err_msg.h"

typedef struct {
    const char*  m_name;
    aclspv_wrd_t m_val;
} s_arg_kv_t;

static const s_arg_kv_t s_flags[] = {
    { "symbol",                          ACLSPV_CTX_FLAG0_SYMBOL },
    { "dump-diagnostics",                ACLSPV_CTX_FLAG0_DUMP_DIAGNOSTICS },
    { "kill-on-diagnostics",             ACLSPV_CTX_FLAG0_KILL_ON_DIAGNOSTICS },
    { "explicit-capability",             ACLSPV_CTX_FLAG0_EXPLICIT_CAPABILITY },
    { "explicit-extension",              ACLSPV_CTX_FLAG0_EXPLICIT_EXTENSION },
    { "explicit-extinst-import",         ACLSPV_CTX_FLAG0_EXPLICIT_EXTINST_IMPORT },
    { "error-unassigned-val-used",       ACLSPV_CTX_FLAG0_ERROR_UNASSIGNED_VAL_USED },
    { "export-by-default",               ACLSPV_CTX_FLAG0_EXPORT_BY_DEFAULT },
    { "inline-by-default",               ACLSPV_CTX_FLAG0_INLINE_BY_DEFAULT },
    { "allow-recursion",                 ACLSPV_CTX_FLAG0_ALLOW_RECURSION },
    { "mat-coop-allow-specid-different", ACLSPV_CTX_FLAG0_MAT_COOP_ALLOW_SPECID_DIFFERENT },
    { "mat-coop-no-transpose-implicit",  ACLSPV_CTX_FLAG0_MAT_COOP_NO_TRANSPOSE_IMPLICIT },
    { "vendor-intel",                    ACLSPV_CTX_FLAG0_VENDOR_INTEL },
    { "vendor-amd",                      ACLSPV_CTX_FLAG0_VENDOR_AMD },
    { "vendor-nv",                       ACLSPV_CTX_FLAG0_VENDOR_NV },
    { "vendor-qcom",                     ACLSPV_CTX_FLAG0_VENDOR_QCOM },
    { NULL, 0 }
};

static const s_arg_kv_t s_addr[] = {
    { "logical",    SpvAddressingModelLogical },
    { "physical32", SpvAddressingModelPhysical32 },
    { "physical64", SpvAddressingModelPhysical64 },
    { "psb64",      SpvAddressingModelPhysicalStorageBuffer64 },
    { NULL,         0 }
};

static const s_arg_kv_t s_mem[] = {
    { "simple",  SpvMemoryModelSimple },
    { "glsl450", SpvMemoryModelGLSL450 },
    { "opencl",  SpvMemoryModelOpenCL },
    { "vulkan",  SpvMemoryModelVulkan },
    { NULL,      0 }
};

static const s_arg_kv_t s_layout[] = {
    { "std430", ACLSPV_LAYOUT_STD430 },
    { "std140", ACLSPV_LAYOUT_STD140 },
    { NULL,     0 }
};

static int s_arg_lookup(const s_arg_kv_t* tbl, const char* name, aclspv_wrd_t* out) {
    for (; tbl->m_name; ++tbl) {
        if (!strcmp(tbl->m_name, name)) {
            *out = tbl->m_val;
            return 0;
        }
    }
    return 1;
}

static int s_parse_uint(const char* str, aclspv_wrd_t* out) {
    const int base = str[0] == '0' && (str[1] == 'x' || str[1] == 'X') ? 16 : 10;
    char* end;
    unsigned long value;

    if (*str < '0' || *str > '9') {
        return 1;
    }
    errno = 0;
    value = strtoul(str, &end, base);
    if (errno || *end || value > 0xFFFFFFFFul) {
        return 1;
    }
    *out = (aclspv_wrd_t)value;
    return 0;
}

#define S_COUNT(a) (sizeof(a) / sizeof(*(a)))

static const uint32_t s_ver_spv[] = { (SPV_VERSION >> 8) & 0xFF };
static const uint32_t s_ver_vk[]  = { 4 };
static const uint32_t s_ver_ocl[] = { 2, 2, 0 };

static int s_parse_ver(const char* str, const uint32_t* max_mnr, size_t num_mjr, uint32_t* mjr, uint32_t* mnr) {
    char* end;
    unsigned long major;
    unsigned long minor;

    if (*str < '0' || *str > '9') {
        return 1;
    }
    errno = 0;
    major = strtoul(str, &end, 10);
    if (errno || *end != '.' || end[1] < '0' || end[1] > '9') {
        return 1;
    }
    minor = strtoul(end + 1, &end, 10);
    if (errno || *end || !major || major > num_mjr || minor > max_mnr[major - 1]) {
        return 1;
    }
    *mjr = (uint32_t)major;
    *mnr = (uint32_t)minor;
    return 0;
}

static const char* s_progname;

static void s_usage(void) {
    const s_arg_kv_t* flag = s_flags;

    printf(
        "Usage: %s [options] [clang args..] <file>\n"
        "Arguments may come in any order; those not listed below go to clang.\n"
        "Options:\n"
        "  -h, --help                     Display this information.\n"
        "  -o <file>                      Place the output into <file> (default: a.spv).\n"
        "                                 If <file> is '-', write the output to stdout.\n"
        "  --aclspv-spv=<major.minor>     SPIR-V version, 1.0 to 1.%u (default: 1.0).\n"
        "  --aclspv-vk=<major.minor>      Vulkan version, 1.0 to 1.4 (default: 1.0).\n"
        "  --aclspv-ocl=<major.minor>     OpenCL version, 1.0 to 1.2, 2.0 to 2.2 or 3.0 (default: 1.2).\n"
        "  --aclspv-addr=<model>          logical | physical32 | physical64 | psb64\n"
        "  --aclspv-mem=<model>           simple | glsl450 | opencl | vulkan\n"
        "  --aclspv-layout=<layout>       std430 | std140\n"
        "  --aclspv-byte-size=<n>         Byte size of sizeof(): 1, 2, 4 or 8 (default: 4).\n"
        "  --aclspv-push-limit=<n>        Max push constant size, at least 1 (default: 0x1000).\n"
        "  --aclspv-<flag>                Enable <flag>.\n"
        "  --aclspv-no-<flag>             Disable <flag>.\n"
        "Flags (default on: symbol, kill-on-diagnostics):\n"
        , s_progname, (unsigned)s_ver_spv[0]);

    for (; flag->m_name; ++flag) {
        printf("  %s\n", flag->m_name);
    }
}

static int s_error(const char* fmt, const char* str1, const char* str2) {
    fprintf(stderr, "%s: error: ", s_progname);
    fprintf(stderr, fmt, str1, str2);
    fputc('\n', stderr);
    return 1;
}

static void s_report(aclspv_compile_t err) {
    const char* msg;
    char code[32];

#define S_MSG_CASE(e) case e: msg = MSG_##e; break;
    switch (err) {
    S_MSG_CASE(ACLSPV_COMPILE_REJECT)
    S_MSG_CASE(ACLSPV_COMPILE_CONFIG)
    S_MSG_CASE(ACLSPV_COMPILE_ABORT)
    S_MSG_CASE(ACLSPV_COMPILE_ALLOC_FAILED)
    S_MSG_CASE(ACLSPV_COMPILE_INVALID_ADDR_MODEL)
    S_MSG_CASE(ACLSPV_COMPILE_INVALID_MDL_COMBO)
    S_MSG_CASE(ACLSPV_COMPILE_ERR_CLANG)
    S_MSG_CASE(ACLSPV_COMPILE_ERR_CXIDX)
    S_MSG_CASE(ACLSPV_COMPILE_ERR_CXTU)
    S_MSG_CASE(ACLSPV_COMPILE_HOST_PENDING)
    default:
        sprintf(code, "%" PRIuLEAST32, err);
        s_error(MSG_CLI_COMPILE_CODE, code, NULL);
        return;
    }
#undef S_MSG_CASE
    s_error("%s", msg, NULL);
}

static unsigned s_print_diag(const x_aclspv_diag* diag) {
    aclspv_diagelm_idx_t idx;
    aclspv_diagelm_idx_t count = aclspv_diag_getnum_elm(diag);
    unsigned nerr = 0;

    for (idx = 0; idx < count; ++idx) {
        const aclspv_diagelm_t* elm = aclspv_diag_getelm(diag, idx);
        const aclspv_diag_path_t* path;
        const char* severity = "error";
        aclspv_diag_strview_t msg;

        if (!elm || elm->m_code == ACLSPV_DIAG_CODE_DIAG_ERR || elm->m_code == ACLSPV_DIAG_CODE_DIAG_FTAL) {
            continue;
        }

        msg = aclspv_diag_getview_msg(diag, elm->m_msg);
        if (!msg.m_sz && elm->m_class == ACLSPV_DIAG_CLASS_ABORT) {
            continue;
        }

        if (elm->m_severity == ACLSPV_DIAG_SEVERITY_WARN
                || (!elm->m_severity && elm->m_class == ACLSPV_DIAG_CLASS_WARN)) {
            severity = "warning";
        } else if (elm->m_severity == ACLSPV_DIAG_SEVERITY_INFO
                || (!elm->m_severity && elm->m_class == ACLSPV_DIAG_CLASS_NOTE)) {
            severity = "note";
        } else {
            ++nerr;
        }

        path = aclspv_diag_getpath(diag, elm->m_file);
        if (path) {
            const aclspv_diag_strview_t name = aclspv_diag_getview_path(diag, path->m_name);
            fprintf(stderr, "%.*s:%" PRIuLEAST32 ":%" PRIuLEAST32 ": ", (int)name.m_sz, name.m_sz ? name.m_p : "",
                    elm->m_begin_line, elm->m_begin_col);
        } else {
            fprintf(stderr, "%s: ", s_progname);
        }
        fprintf(stderr, "%s: %.*s\n", severity, (int)msg.m_sz, msg.m_sz ? msg.m_p : "");
    }
    return nerr;
}

static unsigned s_print_cxdiag(CXDiagnostic diag) {
    const CXDiagnosticSet notes = clang_getChildDiagnostics(diag);
    const unsigned count = clang_getNumDiagnosticsInSet(notes);
    const enum CXDiagnosticSeverity severity = clang_getDiagnosticSeverity(diag);
    unsigned nerr = 0;
    unsigned idx;

    if (severity >= CXDiagnostic_Error) {
        ++nerr;
    }
    if (severity != CXDiagnostic_Ignored) {
        CXString text = clang_formatDiagnostic(diag, clang_defaultDiagnosticDisplayOptions());
        const char* str = clang_getCString(text);

        if (str) {
            fprintf(stderr, "%s\n", str);
        }
        clang_disposeString(text);
    }
    for (idx = 0; idx < count; ++idx) {
        const CXDiagnostic note = clang_getDiagnosticInSet(notes, idx);

        if (note) {
            nerr += s_print_cxdiag(note);
            clang_disposeDiagnostic(note);
        }
    }
    return nerr;
}

static unsigned s_print_clang_diag(CXTranslationUnit tu) {
    const unsigned count = clang_getNumDiagnostics(tu);
    unsigned nerr = 0;
    unsigned idx;

    for (idx = 0; idx < count; ++idx) {
        const CXDiagnostic diag = clang_getDiagnostic(tu, idx);

        if (diag) {
            nerr += s_print_cxdiag(diag);
            clang_disposeDiagnostic(diag);
        }
    }
    return nerr;
}

static void s_print_parse_failure(const char* const* args, int count) {
    const CXIndex idx = clang_createIndex(0, 1);
    CXTranslationUnit tu = NULL;

    if (!idx) {
        return;
    }
    clang_parseTranslationUnit2(idx, NULL, args, count, NULL, 0, CXTranslationUnit_None, &tu);
    if (tu) {
        clang_disposeTranslationUnit(tu);
    }
    clang_disposeIndex(idx);
}

static int s_parse_args(int argc, const char* argv[], aclspv_usrcfg_t* cfg,
                        const char** out_path, int* clang_argc) {
    int argi;
    int nclang = 0;

    for (argi = 1; argi < argc; ++argi) {
        const char* arg = argv[argi];
        const char* opt;
        const char* val;
        char key[16];
        uint32_t mjr, mnr;
        aclspv_wrd_t flag;
        aclspv_wrd_t num;
        int bad;

        if (!(strcmp(arg, "-h") && strcmp(arg, "--help"))) {
            s_usage();
            exit(EXIT_SUCCESS);
        }
        if (!strcmp(arg, "-o")) {
            if (++argi >= argc) {
                return s_error(MSG_CLI_NO_OUT, NULL, NULL);
            }
            *out_path = argv[argi];
            continue;
        }
        if (!strncmp(arg, "-o", 2)) {
            return s_error(MSG_CLI_UNK_OPT, arg, NULL);
        }
        if (strncmp(arg, "--aclspv-", sizeof("--aclspv-") - 1)) {
            argv[++nclang] = arg;
            continue;
        }

        opt = arg + sizeof("--aclspv-") - 1;
        val = strchr(opt, '=');

        if (!val) {
            const int neg = !strncmp(opt, "no-", 3);

            if (s_arg_lookup(s_flags, neg ? opt + 3 : opt, &flag)) {
                return s_error(MSG_CLI_UNK_OPT, arg, NULL);
            }
            if (neg) {
                cfg->m_flag0 &= ~flag;
            } else {
                cfg->m_flag0 |= flag;
            }
            continue;
        }

        if ((size_t)(val - opt) >= sizeof(key)) {
            return s_error(MSG_CLI_UNK_OPT, arg, NULL);
        }
        memcpy(key, opt, (size_t)(val - opt));
        key[val - opt] = '\0';
        ++val;

        if (!strcmp(key, "spv")) {
            bad = s_parse_ver(val, s_ver_spv, S_COUNT(s_ver_spv), &mjr, &mnr);
            if (!bad) {
                cfg->m_ver_spv = aclspv_ver_spv(mjr, mnr);
            }
        } else if (!strcmp(key, "vk")) {
            bad = s_parse_ver(val, s_ver_vk, S_COUNT(s_ver_vk), &mjr, &mnr);
            if (!bad) {
                cfg->m_ver_vk = aclspv_ver_vk2(mjr, mnr);
            }
        } else if (!strcmp(key, "ocl")) {
            bad = s_parse_ver(val, s_ver_ocl, S_COUNT(s_ver_ocl), &mjr, &mnr);
            if (!bad) {
                cfg->m_ver_ocl = aclspv_ver_ocl2(mjr, mnr);
            }
        } else if (!strcmp(key, "addr")) {
            bad = s_arg_lookup(s_addr, val, &cfg->m_mdl_addr);
        } else if (!strcmp(key, "mem")) {
            bad = s_arg_lookup(s_mem, val, &cfg->m_mdl_mem);
        } else if (!strcmp(key, "layout")) {
            bad = s_arg_lookup(s_layout, val, &cfg->m_layout_default);
        } else if (!strcmp(key, "byte-size")) {
            bad = s_parse_uint(val, &num) || (num != 1 && num != 2 && num != 4 && num != 8);
            if (!bad) {
                cfg->m_byte_size_type = num;
            }
        } else if (!strcmp(key, "push-limit")) {
            bad = s_parse_uint(val, &num) || !num;
            if (!bad) {
                cfg->m_max_push_size_limit = num;
            }
        } else {
            return s_error(MSG_CLI_UNK_OPT, arg, NULL);
        }

        if (bad) {
            return s_error(MSG_CLI_BAD_VAL, arg, NULL);
        }
    }
    if (!nclang) {
        return s_error(MSG_CLI_NO_INPUT, NULL, NULL);
    }
    *clang_argc = nclang;
    return 0;
}

int main(int argc, const char* argv[]) {
    int ret = EXIT_FAILURE;
    int clang_argc = 0;
    const char* out_path = "a.spv";
    aclspv_usrcfg_t cfg = {0};
    x_aclspv_ctx* ctx;
    x_aclspv_diag* diag;
    CXIndex idx;
    CXTranslationUnit tu = NULL;
    aclspv_compile_t err;
    unsigned nerr = 0;
    aclspv_wrd_t count = 0;
    aclspv_wrd_t* words = NULL;
    FILE* fp;
    int to_stdout, ok;
    s_progname = argv[0];
    cfg.m_flag0 = ACLSPV_CTX_FLAG0_SYMBOL | ACLSPV_CTX_FLAG0_KILL_ON_DIAGNOSTICS;

    if (s_parse_args(argc, argv, &cfg, &out_path, &clang_argc)) {
        return EXIT_FAILURE;
    }

    ctx = aclspv_ctx_make(&cfg);
    if (!ctx) {
        s_report(ACLSPV_COMPILE_ALLOC_FAILED);
        return EXIT_FAILURE;
    }
    if (ctx->m_err) {
        s_report(ctx->m_err);
        aclspv_ctx_free(ctx);
        return EXIT_FAILURE;
    }

    diag = aclspv_diag_make(ctx);
    if (!diag) {
        s_report(ACLSPV_COMPILE_ALLOC_FAILED);
        aclspv_ctx_free(ctx);
        return EXIT_FAILURE;
    }
    aclspv_ctx_change_diag(diag, ctx);

    idx = clang_createIndex(0, 0);
    if (!idx) {
        err = ACLSPV_COMPILE_ERR_CXIDX;
    } else {
        const enum CXErrorCode cxerr = clang_parseTranslationUnit2(idx, NULL, argv + 1, clang_argc,
                                                                   NULL, 0, CXTranslationUnit_None, &tu);

        if (cxerr == CXError_Success && tu) {
            nerr = s_print_clang_diag(tu);
            err = aclspv_ctx_build1(ctx, tu);
            if (!err && nerr) {
                err = ACLSPV_COMPILE_REJECT;
            }
            clang_disposeTranslationUnit(tu);
        } else {
            if (cxerr == CXError_Failure) {
                s_print_parse_failure(argv + 1, clang_argc);
            }
            err = ACLSPV_COMPILE_ERR_CXTU;
        }
        clang_disposeIndex(idx);
    }
    nerr += s_print_diag(diag);

    if (!err) {
        err = aclspv_dump_ctx_output(ctx, &count, &words);
    }

    if (err) {
        s_report(err == ACLSPV_COMPILE_UNHANDLED && nerr ? ACLSPV_COMPILE_REJECT : err);
    } else {
        to_stdout = !strcmp(out_path, "-");
        fp = to_stdout ? stdout : fopen(out_path, "wb");

        if (!fp) {
            s_error(MSG_CLI_OPEN, out_path, strerror(errno));
        } else {
            ok = fwrite(words, sizeof(*words), count, fp) == count;
            if (to_stdout) {
                ok = !fflush(fp) && ok;
            } else {
                ok = !fclose(fp) && ok;
                if (!ok) {
                    remove(out_path);
                }
            }

            if (ok) {
                ret = EXIT_SUCCESS;
            } else {
                s_error(MSG_CLI_WRITE, out_path, NULL);
            }
        }
    }

    free(words);
    aclspv_ctx_change_diag(NULL, ctx);
    aclspv_diag_free(diag);
    aclspv_ctx_free(ctx);
    return ret;
}
