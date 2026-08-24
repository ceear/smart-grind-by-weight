#pragma once
class SettingsService {
public:
    bool get_bool(const char*) const { return true; }
};
inline SettingsService settings_service;
