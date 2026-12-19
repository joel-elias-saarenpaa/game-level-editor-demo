#pragma once

void start_source_watcher(bool verbose, void (*on_src_files_changed)(void));
void stop_source_file_watcher();
