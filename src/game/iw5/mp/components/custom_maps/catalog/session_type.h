#pragma once
// Included after map_picker.h. Pure classification only; no dvar lookup,
// native readiness lease, party creation or local-client admission is granted.
// Values are onlinegame,splitscreen,systemlink,systemlink_host,xblive_privatematch.
// Retail Private/Split entry changes the four mode flags but does not clear
// systemlink_host. That flag is applicable only when systemlink is true.
inline ::iw5_custom_map_menu::Session PickerClassifySession(const std::uint32_t *values)
{
    if (!values)
        return ::iw5_custom_map_menu::UnsupportedSession;
    for (unsigned i = 0; i < 5u; ++i)
        if (values[i] > 1u)
            return ::iw5_custom_map_menu::UnsupportedSession;
    if (!values[0] && !values[1] && values[2] && values[3] && !values[4])
        return ::iw5_custom_map_menu::SystemLink;
    if (values[0] && !values[1] && !values[2] && values[4])
        return ::iw5_custom_map_menu::PrivateMatch;
    if (!values[0] && values[1] && !values[2] && !values[4])
        return ::iw5_custom_map_menu::SplitScreen;
    return ::iw5_custom_map_menu::UnsupportedSession;
}
