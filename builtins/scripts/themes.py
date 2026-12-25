"""Shared theme classifier for target-independent builtins (GCC and clang).

classify(name, header=None, langs="") -> theme path such as "atomic/gnu" or "libc/math".
A libc header, when the compiler records one, wins over name patterns.
"""
import re

RULES = [
    (r"^__atomic_", "atomic/gnu"),
    (r"^__sync_", "atomic/sync"),
    (r"^__c11_atomic_", "atomic/c11"),
    (r"^__scoped_atomic_", "atomic/scoped"),
    (r"^__opencl_atomic_", "atomic/opencl"),
    (r"^__hip_atomic_", "atomic/hip"),
    (r"^__builtin_(memory_)?(atomic|sync)_", "atomic/gnu"),
    (r"^__coro_|^__builtin_coro_", "coroutine"),
    (r"^__builtin___\w+_chk$|_chk$|object_size$", "fortify"),
    (r"_overflow(_p)?$", "arith/overflow"),
    (r"^__builtin_(addc|subc)[bslk]?l*$|^__builtin_(addcb|addcs|addc|addcl|addcll|subcb|subcs|subc|subcl|subcll)$", "arith/carry"),
    (r"^__builtin_(elementwise)_", "vector/elementwise"),
    (r"^__builtin_reduce_", "vector/reduce"),
    (r"^__builtin_matrix_", "vector/matrix"),
    (r"^__builtin_masked_|^__builtin_(shufflevector|convertvector|shuffle|shuffle_dynamic|vectorelements|vec_ext\w*|nontemporal_\w+)$", "vector/generic"),
    (r"^__builtin_(clz|ctz|popcount|parity|ffs|clrsb|bswap|bitreverse|rotate(left|right)|stdc_|bit_ceil|bit_floor|bit_width|has_single_bit|crc|rev_crc)\w*$", "bits"),
    (r"^__builtin_(isnan|isinf|isinf_sign|isfinite|isnormal|issubnormal|iszero|issignaling|isfpclass|fpclassify|signbit|iseqsig|isgreater|isgreaterequal|isless|islessequal|islessgreater|isunordered|finite)\w*$", "float/classify"),
    (r"^__builtin_(nan|nans|inf|huge_val|nanf|nansf|inff|huge_valf)\w*$", "float/constants"),
    (r"^__builtin_(flt_rounds|set_flt_rounds|fegetround|fesetround|feclearexcept|feraiseexcept|get_fpscr|set_fpscr|arithmetic_fence|canonicalize\w*)$", "float/environment"),
    (r"^__arithmetic_fence$", "float/environment"),
    (r"^__builtin_(va_\w+|ms_va_\w+|c23_va_start|apply|apply_args|return|next_arg|saveregs|args_info|aggregate_incoming_address)$", "varargs"),
    (r"^__builtin_(return_address|frame_address|extract_return_addr|frob_return_addr|dwarf_cfa|dwarf_sp_column|init_dwarf_reg_size_table|eh_return\w*|unwind_init|setjmp|longjmp|nonlocal_goto|setjmp_setup|setjmp_receiver|update_setjmp_buf|stack_address|sponentry|eh_\w+|unwind_\w+|cxa_\w+|preserve_access_index|call_with_static_chain|adjust_trampoline|init_trampoline|init_heap_trampoline|init_descriptor|adjust_descriptor|stack_save|stack_restore|stack_protect\w*|frame_pointer)$", "frame"),
    (r"^__builtin_(alloca\w*|stack_\w+|__builtin_alloca\w*)$|^_?alloca$", "stack"),
    (r"^__builtin_(expect|expect_with_probability|unpredictable|unreachable|assume|assume_aligned|assume_separate_storage|trap|debugtrap|verbose_trap|prefetch|speculation_safe_value|nondeterministic_value|allow_runtime_check|allow_sanitize_check|launder|clear_padding|zero_non_value_bits|counted_by_ref|get_vtable_pointer|ptrauth_\w+|annotation|is_aligned|align_up|align_down|observable_checkpoint|clear_cache|__clear_cache|dump_struct|dynamic_alloca)$|^__clear_cache$", "hints"),
    (r"^__builtin_(is_constant_evaluated|constant_p|choose_expr|types_compatible_p|classify_type|has_attribute|offsetof|bit_cast|tgmath|complex|call_with_static_chain|FILE|FILE_NAME|FUNCTION|FUNCSIG|LINE|COLUMN|source_location|available|sycl_\w+|astype|is_virtual_base_of|is_within_lifetime|structured_binding_size|trivially_relocate|is_\w+|counted_by|get_counted_by|operator_new|operator_delete|addressof|function_start|preserve_\w+|btf_type_id|omp_required_simd_align|cpu_dispatch|cpu_specific|std_\w+|as_const|forward\w*|move\w*)$", "language"),
    (r"^__builtin_(cpu_supports|cpu_is|cpu_init|cpu_supports_all|init_cpu_features)\w*$", "cpu"),
    (r"^__builtin_(dump_struct|printf|annotation)$", "debug"),
    (r"^__builtin_(memcpy_inline|memset_inline|char_memchr|memmove_inline)$|^__warn_memset_zero_len$", "libc/string"),
    (r"^__builtin_(exp10(f|l|f16|f128)?|sincospi[fl]?|powi[fl]?)$", "libc/math"),
    (r"^__builtin_(readcyclecounter|readsteadycounter|thread_pointer|set_thread_pointer|extend_pointer)$", "machine"),
    (r"^__builtin___get_unsafe_stack_\w+$", "stack"),
    (r"^__builtin_(stdarg_start|zos_va_\w+)$", "varargs"),
    (r"^__builtin_(os_log_\w+|__CFStringMakeConstantString|__NSStringMakeConstantString|objc_\w+)$", "objc"),
    (r"^__xray_", "sanitizer"),
    (r"^__builtin_hlsl_|^__hlsl_", "hlsl"),
    (r"^__addressof$|^__builtin_(invoke|meta_\w+|get_device_side_mangled_name)$", "language"),
    (r"^__builtin_assume_dereferenceable$", "hints"),
    (r"^__is_|^__has_(trivial|nothrow|virtual|unique)_|^__reference_|^__array_(extent|rank)$|^__can_pass_in_regs$|^__underlying_type$|^__remove_|^__add_|^__decay$|^__make_signed$|^__make_unsigned$|^__builtin_(common_type|dedup_pack|sort_pack)$|^__type_pack_element$|^__make_integer_seq$|^__datasizeof$|^__hlsl_spirv_type$|^__builtin_types_compatible_p$", "type_traits"),
    (r"^__builtin_(GOMP|GOACC|omp|acc)_|^__builtin_(GOMP|GOACC)_", "openmp"),
    (r"^__builtin_(tm|_ITM|ITM)_|^__builtin__ITM_", "transactional_memory"),
    (r"^__(asan|tsan|ubsan|msan|hwasan|sanitizer|sanitizer_cov)_|^__builtin___(asan|tsan|ubsan|hwasan|sanitizer)", "sanitizer"),
    (r"^(__builtin_)?(abort|abs|labs|llabs|imaxabs|uabs|ulabs|ullabs|umaxabs|calloc|malloc|realloc|free|posix_memalign|aligned_alloc|exit|_exit|_Exit|quick_exit|at_quick_exit|atexit)$", "libc/stdlib"),
    (r"^(__builtin_)?(execl|execlp|execle|execv|execvp|execve|fork)$", "libc/unistd"),
    (r"^(__builtin_)?(gettext|dgettext|dcgettext)$", "libc/libintl"),
    (r"^(__builtin_)?(strftime|strfmon)$", "libc/time"),
    (r"^__builtin_bit(compress|expand)g$|^__builtin_clmulg$", "bits"),
    (r"^__builtin_assoc_barrier$", "float/environment"),
    (r"^__cyg_profile_func_|^__builtin___hardcfr_|^__builtin___strub_", "instrumentation"),
    (r"^(__builtin_)?__gcc_nested_func_ptr_|^__builtin_call_(code_address|static_chain)$", "frame"),
    (r"^__builtin_(memcmp_eq|strcmp_eq|strncmp_eq)$", "libc/string"),
    (r"^__builtin_speculation_safe_value_\w+$", "hints"),
]
COMPILED = [(re.compile(p), t) for p, t in RULES]

HEADER_THEMES = {
    "STDIO_H": "libc/stdio", "STDLIB_H": "libc/stdlib", "STRING_H": "libc/string",
    "STRINGS_H": "libc/strings", "MATH_H": "libc/math", "COMPLEX_H": "libc/complex",
    "CTYPE_H": "libc/ctype", "WCTYPE_H": "libc/wctype", "WCHAR_H": "libc/wchar",
    "SETJMP_H": "frame", "MALLOC_H": "libc/stdlib", "UNISTD_H": "libc/unistd",
    "STDARG_H": "varargs", "FENV_H": "float/environment", "INTRIN_H": "ms",
    "BLOCKS_H": "objc", "OBJC_MESSAGE_H": "objc", "OBJC_EXCEPTION_H": "objc",
    "PTHREAD_H": "libc/pthread", "MEMORY": "language", "UTILITY": "language",
    "STDBIT_H": "bits", "STDCKDINT_H": "arith/overflow", "IMMINTRIN_H": "x86",
    "EMMINTRIN_H": "x86", "XMMINTRIN_H": "x86", "ARMINTR_H": "ms", "INTRIN0_H": "ms",
    "INTRIN": "ms", "LIBINTL_H": "libc/libintl", "INTTYPES_H": "libc/inttypes",
    "STDATOMIC_H": "atomic/c11", "SYS_STAT_H": "libc/unistd",
    "OBJC_OBJC_EXCEPTION_H": "objc", "OBJC_OBJC_AUTO_H": "objc", "OBJC_RUNTIME_H": "objc",
    "OBJC_OBJC_SYNC_H": "objc", "FOUNDATION_NSOBJCRUNTIME_H": "objc", "SETJMPEX_H": "frame",
    "SYS_SOCKET_H": "libc/socket", "POLL_H": "libc/poll",
}

MS_NAME = re.compile(r"^(_Interlocked|_InterlockedCompare|__readfs|__writefs|__readgs|__writegs|_BitScan|__debugbreak|__fastfail|_ReturnAddress|_AddressOfReturnAddress|__noop|__assume|_byteswap|_rotl|_rotr|_lrotl|_lrotr|__annotation|__exception_code|__abnormal_termination|_exception_code|_abnormal_termination|__iso_volatile|_bittest|__lzcnt|__popcnt|__builtin_ms_|_InterlockedExchange|_mm_|__nop|__cpuid|__getReg|__break|_Mul|__mul|_umul|_mul|__shift|__ll_|__ull_|__emul|__stos|__movs|__inbyte|__outbyte|__halt|_disable|_enable|__int2c|__ud2|__readmsr|__writemsr|__readcr|__writecr|__readdr|__writedr)")


def lib_header_theme(header):
    if not header or header in ("NO_HEADER", ""):
        return None
    return HEADER_THEMES.get(header, "libc/" + header.lower().replace("_h", ""))


def classify(name, header=None, langs=""):
    t = lib_header_theme(header)
    if t:
        return t
    if "MS_LANG" in langs or "ALL_MS_LANGUAGES" in langs:
        return "ms"
    if "OCL" in langs or "OPENCL" in langs:
        return "opencl"
    if "HLSL" in langs:
        return "hlsl"
    if "OBJC" in langs:
        return "objc"
    for rx, theme in COMPILED:
        if rx.search(name):
            return theme
    if MS_NAME.search(name):
        return "ms"
    return None
