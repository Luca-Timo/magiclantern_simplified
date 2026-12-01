#ifndef _platform_lens_h
#define _platform_lens_h

/* Digic 8 brings new properties:
 * PROP_LENS_STATIC_DATA  = PROP_LENS + PROP_LENS_NAME + ???
 * PROP_LENS_DYNAMIC_DATA = PROP_LV_LENS + ???
 *
 * Those are quite huge, they size depend on camera.
 * So far we have data from following models:
 *             M50   SX740    R     RP    SX70   250D   850D   R5/R6
 * STATIC     0x138  0x178  0x184  0x184  0x180  0x180  0x1C8  0x1C8
 * DYNAMIC    0x84   0x8C   0x90   0x90   0x90   0x8C   0x90   0x94
 * DryOS ICU   P2     P3     P4     P4     P4     P5     P8     P9
 *
 * A lot of PROP_LENS_STATIC_DATA can be decoded via `readid` evshell function.
 * Some can be decoded via ShootingInfoEx (models like SX70 don't have readid...)
 *
 * Structs seems to have `packed` attribute set, thus fields moving left and
 * right between models. For easier debugging I left those paddings filled in.
 */
struct prop_lens_static_data
{
        uint8_t                 attached;
        uint8_t                 type;                          // 90 EF, 91 RF
        uint8_t                 LENSID[38];                    // LENSID
        uint16_t                lens_id;                       // and yes, this one is lens_id...
        uint16_t                lens_id_ext;
        uint16_t                fl_wide;
        uint16_t                fl_tele;
        uint8_t                 lens_serial[5];
        uint8_t                _unk_02[24];                    // Not referenced in readid
        uint8_t                 extender_id[6];
        uint8_t                 lens_firm_ver[3];
        uint8_t                 field_vision;
        uint8_t                 lens_type;
        uint8_t                 extenderMountInfo;
        uint8_t                 lens_name_len;
        char                    lens_name[73];
        uint8_t                _unk_03[65];                    // Not referenced in readid
        uint8_t                 mount_size;
        uint8_t                 lens_switch_exists;
        uint8_t                 lens_af_func_exists;
        uint8_t                 lens_mf_funct_exists;
        uint8_t                 lens_is_switch_exists;
        uint8_t                 lens_is_funct_exists;
        uint8_t                 af_speed_setting_available;
        uint8_t                 dafLimitFno;
        uint8_t                 distortionCorrectionInfo;
        uint8_t                 bcfInfo;
        uint8_t                 lens_id_1292;
        uint8_t                 emd_hot_limit;
        uint8_t                 aberationControl;              // DNE on 850D
        uint8_t                 _pad_01;
        uint16_t                zoom_pos_size;
        uint16_t                focus_pos_size;
        uint16_t                fine_focus_size;
        uint16_t                av_stop_div;
        uint8_t                 av_slow_enable;
        uint8_t                 av_dlp_lens;
        uint16_t                av_dlp_max_spd;
        uint16_t                av_dlp_silent_spd;
        uint16_t                av_dlp_min_spd;
        uint8_t                _unk_04[150];
        uint8_t                 extendMagnificationVal;
        uint8_t                _unk_05;
        uint16_t                ois_shift_max;
        uint8_t                 colorBalance;                  // DNE on 850D
        uint8_t                 pza_exists;
        uint8_t                 pza_id[5];
        uint8_t                 pza_firm_ver[3];
        uint8_t                 pza_firmup;
        uint8_t                 dlAdp_count;
        uint32_t                dlAdp1_id;
        uint8_t                 dlAdp1_func1;
        uint8_t                 dlAdp1_firm_ver[3];
        uint32_t                dlAdp2_id;
        uint8_t                 dlAdp2_func1;
        uint8_t                 dlAdp2_firm_ver[3];
        uint8_t                _unk_06;
        uint8_t                 demandWarnDispFromLens;
        uint8_t                 demandWarnDispFromAdp;
        uint8_t                _unk_07[13];
        /* R5 2.1.0: 0x1D0 bytes (PropertyMgr post 0xe07ea24a from 0xe057770c with
         * 0x1D0; getter 0xe0110264 copies 0x1D0). Canon's code reads lens_id
         * (0x28), lens_id_ext (0x2a), fl_tele (0x2e), extender_id (0x4d) and
         * extenderMountInfo (0x58) at the offsets above. Where the 8 new bytes sit
         * is not known: appended here, so fields after 0x58 (lens_name,
         * lens_is_funct_exists...) are unverified on 2.1.0. */
        uint8_t                _unk_210[8];
};

SIZE_CHECK_STRUCT( prop_lens_static_data, 0x1D0 );

/*
 * PROP_LENS_DYNAMIC_DATA structure
 *
 * For PROP_LENS_DYNAMIC_DATA it is a bit hard to track in decomp. Full content
 * is copied a lot between different subsystems.
 *
 * However after a lot of tracking I found function that names a lot of fields.
 * See _prints_dynamic_data(dynamic*, static*).
 * M50.110: e06e6dbc, R180: e02307b8, 250D.100: e06469f8...
 * Function easy to trace with print starting with "AVEF:0x%x"(...)
 *
 * There's also another function, see R180 e0381a64. On param2 it takes
 * "ShootingInfoEx" structure. This struct is a bundle of multiple structs,
 * including lens dynamic data.
 * Scroll to a debug print "ShootingInfoEx:LensDynamicInfo avef:%x"(...)
 * First field of "ShootingInfoEx" used by that print is also first field of
 * prop_lens_dynamic_data embedded into "ShootingInfoEx".
 */
/*
 * R5 2.1.0: PROP_LENS_DYNAMIC_DATA is 0x90 bytes (PropertyMgr post 0xe07ea24a
 * from 0xe057778a: id 0x80020037, data RAM 0x130c58, size 0x90), not the
 * R6-style 0x94 this header used, so ML's handler ignored it ("0mm").
 * From the LiveView RAM dump (2026-11-30), taken with NO electronic lens
 * reporting (static data: attached 0, lens id 0, no name): 50 at 0x40 and 0x42,
 * most likely Canon's no-lens default (IBIS assumes 50 mm), AVEF.. = 0x540.
 * So FL at 0x40 is a strong hint, NOT verified with a real lens; the R6 layout
 * had it at 0x4e. Fields after focal_len_image keep the R6 order: unverified.
 * To verify on the camera: read 0x130c58 (0x90 bytes, Canon's copy) over USB
 * with a zoom at several focal lengths (camera backlog).
 */
struct prop_lens_dynamic_data {
        uint16_t                AVEF;             // 0x00
        uint16_t                AVO;              // 0x02
        uint16_t                AVMAX;            // 0x04
        uint16_t                AVD;              // 0x06
        uint16_t                NowAvRF;          // 0x08
        uint16_t                NowAvEF;          // 0x0a
        uint8_t                _unk_0c[0x34];     // jsstep, IDC, po* in the R6 layout; not decoded
        uint16_t                FL;               // 0x40 likely (no-lens default 50)
        uint16_t                focal_len_image;  // 0x42 likely (same value)
        uint16_t                focus_far;        // 0x44 assumed
        uint16_t                focus_near;       // 0x46 assumed
        uint16_t                zoomPos;          // 0x48 assumed
        uint16_t                focusPos;         // 0x4a assumed
        uint16_t                fineFocusPos;     // 0x4c assumed
        uint16_t                HighResoZoomPos;  // 0x4e assumed
        uint16_t                HighResoFocusPos; // 0x50 assumed
        uint8_t                 abstat;           // 0x52 assumed
        uint8_t                 st1;              // 0x53 assumed
        uint8_t                 st2;              // 0x54 assumed
        uint8_t                 st3;              // 0x55 assumed: not used on R5 (lens.c)
        uint8_t                 st4;
        uint8_t                 st5;
        uint8_t                _unk_58[0x38];
};

SIZE_CHECK_STRUCT( prop_lens_dynamic_data, 0x90 );

#endif
