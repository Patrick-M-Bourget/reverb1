# Keep host identity stable across releases.
plugkit_add_effect(reverb1
    PRODUCT_NAME "reverb1"
    COMPANY_NAME "Patrick Bourget"
    BUNDLE_ID "com.pbourget.reverb1"
    PLUGIN_MANUFACTURER_CODE Pmbg
    PLUGIN_CODE Rv01
    UI_MODULE reverb
    LTO "${REVERB1_LTO}"
    STRIP "${REVERB1_STRIP}")
