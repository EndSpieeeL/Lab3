#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <errno.h>

#define MAX_PATH 4096
#define ERROR -1
#define DIRECTORY_PERMISSIONS (S_IRWXU | S_IRGRP | S_IXGRP | S_IROTH | S_IXOTH)
#define CURRENT_DIR "."
#define PARENT_DIR ".."
#define EXPECTED_ARGC 2
#define SUCCESS 0
#define EQUAL 0

void reverse_string(const char* str, char* result) {
    size_t len = strlen(str);
    for (size_t i = 0; i < len; i++) {
        result[i] = str[len - 1 - i];
    }
    result[len] = '\0';
}

int reverse_file_data(long file_size, FILE* source, const char* source_path, FILE* dest) {
    const long BUFFER_SIZE = 1024;
    char buffer[BUFFER_SIZE];
    long bytes_read = 0;
    int seek_result;

    for (long pos = file_size; pos > 0; pos -= bytes_read) {
        long chunk_size = (pos >= BUFFER_SIZE) ? BUFFER_SIZE : pos;
        long read_pos = pos - chunk_size;

        seek_result = fseek(source, read_pos, SEEK_SET);
        if (seek_result == ERROR) {
            fprintf(stderr, "Error seeking in file %s\n", source_path);
            return ERROR;
        }

        bytes_read = fread(buffer, 1, chunk_size, source);
        if (bytes_read != chunk_size && ferror(source) != SUCCESS) {
            fprintf(stderr, "File read error: read %ld instead of %ld\n", bytes_read, chunk_size);
            return ERROR;
        }

        for (long i = 0; i < bytes_read / 2; i++) {
            char tmp = buffer[i];
            buffer[i] = buffer[bytes_read - 1 - i];
            buffer[bytes_read - 1 - i] = tmp;
        }

        long bytes_written = fwrite(buffer, 1, bytes_read, dest);
        if (bytes_written != bytes_read) {
            fprintf(stderr, "Write error: written %ld instead of %ld\n", bytes_written, bytes_read);
            return ERROR;
        }
    }

    return SUCCESS;
}

int copy_reversed_file(const char* source_path, const char* dest_path) {
    FILE* source = fopen(source_path, "rb");
    if (source == NULL) {
        perror("[copy_reversed_file] Error opening source file");
        return ERROR;
    }

    FILE* dest = fopen(dest_path, "wb");
    if (dest == NULL) {
        perror("[copy_reversed_file] Error creating destination file");
        fclose(source);
        return ERROR;
    }

    if (fseek(source, 0, SEEK_END) == ERROR) {
        fprintf(stderr, "Error seeking in file %s\n", source_path);
        fclose(source);
        fclose(dest);
        return ERROR;
    }

    long file_size = ftell(source);
    if (file_size == ERROR) {
        perror("[copy_reversed_file] Error getting file size");
        fclose(source);
        fclose(dest);
        return ERROR;
    }

    int result = reverse_file_data(file_size, source, source_path, dest);
    fclose(source);
    fclose(dest);
    return result;
}

void get_base_name(const char* path, char* result) {
    const char* last_slash = strrchr(path, '/');

    if (last_slash == NULL) {
        strcpy(result, path);
        return;
    }

    if (*(last_slash + 1) == '\0') {
        size_t len = strlen(path);
        while (len > 0 && path[len - 1] == '/') {
            len--;
        }

        char trimmed[MAX_PATH];
        if (len >= MAX_PATH) {
            len = MAX_PATH - 1;
        }
        strncpy(trimmed, path, len);
        trimmed[len] = '\0';

        last_slash = strrchr(trimmed, '/');
        if (last_slash == NULL) {
            strcpy(result, trimmed);
        } else {
            strcpy(result, last_slash + 1);
        }
        return;
    }

    strcpy(result, last_slash + 1);
}

int build_target_directory_path(const char* source_dir, char* target_dir_path) {
    char source_dir_name[MAX_PATH];
    char reversed_name[MAX_PATH];

    get_base_name(source_dir, source_dir_name);
    reverse_string(source_dir_name, reversed_name);

    int written = snprintf(target_dir_path, MAX_PATH, "%s/%s", CURRENT_DIR, reversed_name);
    if (written == ERROR) {
        perror("Error in build_target_directory_path (snprintf)");
        return ERROR;
    }
    if (written >= MAX_PATH) {
        fprintf(stderr, "Error: target directory path too long\n");
        return ERROR;
    }

    return SUCCESS;
}

int copy_reversed_regular_file(struct dirent* entry, const char* target_dir_path, const char* source_path) {
    struct stat statbuf;
    char dest_path[MAX_PATH];

    if (lstat(source_path, &statbuf) == ERROR) {
        perror("[copy_reversed_regular_file] Error getting file info");
        return ERROR;
    }

    if (!S_ISREG(statbuf.st_mode)) {
        return SUCCESS;
    }

    char reversed_filename[MAX_PATH];
    reverse_string(entry->d_name, reversed_filename);

    int written = snprintf(dest_path, MAX_PATH, "%s/%s", target_dir_path, reversed_filename);
    if (written == ERROR) {
        perror("Error in copy_reversed_regular_file (snprintf)");
        return ERROR;
    }
    if (written >= MAX_PATH) {
        fprintf(stderr, "Error: path %s/%s too long\n", target_dir_path, reversed_filename);
        return ERROR;
    }

    printf("Copying %s -> %s\n", source_path, dest_path);

    if (copy_reversed_file(source_path, dest_path) == ERROR) {
        fprintf(stderr, "Error copying file %s\n", entry->d_name);
        return ERROR;
    }

    return SUCCESS;
}

int process_directory_contents(DIR* dir, const char* source_dir, const char* target_dir_path) {
    char source_path[MAX_PATH];
    struct dirent* entry;

    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, CURRENT_DIR) == EQUAL || strcmp(entry->d_name, PARENT_DIR) == EQUAL) {
            continue;
        }

        int written = snprintf(source_path, MAX_PATH, "%s/%s", source_dir, entry->d_name);
        if (written == ERROR) {
            perror("Error in process_directory_contents (snprintf)");
            return ERROR;
        }
        if (written >= MAX_PATH) {
            fprintf(stderr, "Error: file path too long: %s/%s\n", source_dir, entry->d_name);
            continue;
        }

        if (copy_reversed_regular_file(entry, target_dir_path, source_path) == ERROR) {
            return ERROR;
        }
    }

    return SUCCESS;
}

int mirror_directory(const char* source_dir) {
    DIR* dir;
    char target_dir_path[MAX_PATH];
    struct stat statbuf;

    if (lstat(source_dir, &statbuf) == ERROR) {
        perror("[mirror_directory] Error getting info about source directory");
        return ERROR;
    }

    if (!S_ISDIR(statbuf.st_mode)) {
        fprintf(stderr, "Error: %s is not a directory\n", source_dir);
        return ERROR;
    }

    if (build_target_directory_path(source_dir, target_dir_path) == ERROR) {
        return ERROR;
    }

    dir = opendir(source_dir);
    if (dir == NULL) {
        perror("[mirror_directory] Error opening source directory");
        return ERROR;
    }

    if (mkdir(target_dir_path, DIRECTORY_PERMISSIONS) == ERROR) {
        if (errno != EEXIST) {
            perror("[mirror_directory] Error creating target directory");
            closedir(dir);
            return ERROR;
        }
    }

    printf("Created directory: %s\n", target_dir_path);

    int result = process_directory_contents(dir, source_dir, target_dir_path);
    closedir(dir);
    return result;
}

int main(int argc, char* argv[]) {
    if (argc != EXPECTED_ARGC) {
        fprintf(stderr, "Usage: %s <source_directory>\n", argv[0]);
        return EXIT_FAILURE;
    }

    if (mirror_directory(argv[1]) == ERROR) {
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}