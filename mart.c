#include "mart.h"

static UserRole current_role = ROLE_KASIR;
static Barang* head_barang = NULL;
static int next_id = 1;
static Mutex inventory_mutex;

typedef enum {
    MART_JOB_LIST,
    MART_JOB_SEARCH,
    MART_JOB_CREATE,
    MART_JOB_UPDATE,
    MART_JOB_DELETE,
    MART_JOB_BUY
} MartJobOperation;

typedef enum {
    MART_RESULT_FAILED,
    MART_RESULT_OK,
    MART_RESULT_NOT_FOUND,
    MART_RESULT_OUT_OF_STOCK,
    MART_RESULT_OUT_OF_MEMORY,
    MART_RESULT_TOTAL_OVERFLOW
} MartJobResult;

typedef struct {
    MartJobOperation operation;
    int id;
    int price;
    int stock;
    int quantity;
    char text[32];
    MartJobResult result;
    int result_value;
} MartJob;

typedef char MartJobContextFits[sizeof(MartJob) <= THREAD_CONTEXT_SIZE ? 1 : -1];

static Barang* find_barang_unlocked(int id) {
    Barang* current = head_barang;
    while (current && current->id != id) current = current->next;
    return current;
}

static bool copy_item_name(char* destination, const char* source) {
    if (!source) return false;
    size_t length = strlen(source);
    if (length == 0 || length >= sizeof(((Barang*)0)->nama)) return false;
    for (size_t i = 0; i < length; i++) destination[i] = ascii_to_lower(source[i]);
    destination[length] = '\0';
    return true;
}

static bool add_barang_unlocked(const char* name, int price, int stock) {
    if (next_id <= 0 || next_id == 2147483647) return false;
    Barang* item = (Barang*)kmalloc(sizeof(Barang));
    if (!item) return false;
    item->id = next_id++;
    copy_item_name(item->nama, name);
    item->harga = price;
    item->stok = stock;
    item->next = NULL;

    if (!head_barang) {
        head_barang = item;
    } else {
        Barang* current = head_barang;
        while (current->next) current = current->next;
        current->next = item;
    }
    return true;
}

void mart_init(void) {
    mutex_init(&inventory_mutex, "inventory_mutex");
    current_role = ROLE_MANAGER;
    head_barang = NULL;
    next_id = 1;
    if (!add_barang_unlocked("Indomie_Goreng", 3500, 50) ||
        !add_barang_unlocked("Aqua_600ml", 4000, 40) ||
        !add_barang_unlocked("Kopi_Kapal_Api", 2000, 100) ||
        !add_barang_unlocked("Beras_Sania_5kg", 72000, 15) ||
        !add_barang_unlocked("Roti_Tawar_Sari", 15000, 20)) {
        kprint("[ERROR] Gagal memuat seluruh inventaris awal.\n");
    }
    current_role = ROLE_KASIR;
}

void cmd_login(const char* role_str, const char* password) {
    if (strcmp(role_str, "manager") == 0) {
        if (!password || strcmp(password, "manager123") != 0) {
            current_role = ROLE_KASIR;
            term_set_color(12, 0);
            kprint("[AUTH] Password manager salah. Akses kembali sebagai KASIR.\n");
            term_set_color(15, 0);
            return;
        }
        current_role = ROLE_MANAGER;
        term_set_color(10, 0);
        kprint("[AUTH] Login berhasil sebagai MANAGER (Akses Penuh).\n");
    } else if (strcmp(role_str, "kasir") == 0) {
        current_role = ROLE_KASIR;
        term_set_color(11, 0);
        kprint("[AUTH] Login berhasil sebagai KASIR (Akses Terbatas).\n");
    } else {
        term_set_color(12, 0);
        kprint("[AUTH] Role tidak dikenal! Gunakan: login kasir | login manager\n");
    }
    term_set_color(15, 0);
}

static int mart_job_entry(void* context) {
    MartJob* job = (MartJob*)context;
    job->result = MART_RESULT_FAILED;
    mutex_lock(&inventory_mutex);

    if (job->operation == MART_JOB_LIST) {
        static const int KW[4] = { 3, 22, 10, 5 };
        kprint("=== KATALOG INVENTARIS SOS ===\n");
        tbl_border(KW, 4);
        tbl_cell("ID", KW[0], true); tbl_cell("NAMA BARANG", KW[1], false);
        tbl_cell("HARGA (Rp)", KW[2], true); tbl_cell("STOK", KW[3], true); tbl_end();
        tbl_border(KW, 4);
        if (!head_barang) {
            tbl_cell("(Katalog kosong)", 22 + 3 + 10 + 5 + 9, false);
            tbl_end();
        } else {
            for (Barang* item = head_barang; item; item = item->next) {
                tbl_cell_int(item->id, KW[0]);
                tbl_cell(item->nama, KW[1], false);
                tbl_cell_int(item->harga, KW[2]);
                tbl_cell_int(item->stok, KW[3]);
                tbl_end();
            }
        }
        tbl_border(KW, 4);
        job->result = MART_RESULT_OK;
    } else if (job->operation == MART_JOB_SEARCH) {
        static const int KW[4] = { 3, 22, 10, 5 };
        kprint("Hasil pencarian untuk '"); kprint(job->text); kprint("':\n");
        tbl_border(KW, 4);
        tbl_cell("ID", KW[0], true); tbl_cell("NAMA BARANG", KW[1], false);
        tbl_cell("HARGA (Rp)", KW[2], true); tbl_cell("STOK", KW[3], true); tbl_end();
        tbl_border(KW, 4);
        int found = 0;
        for (Barang* item = head_barang; item; item = item->next) {
            if (str_contains_icase(item->nama, job->text)) {
                tbl_cell_int(item->id, KW[0]);
                tbl_cell(item->nama, KW[1], false);
                tbl_cell_int(item->harga, KW[2]);
                tbl_cell_int(item->stok, KW[3]);
                tbl_end();
                found++;
            }
        }
        if (found == 0) {
            tbl_cell("(tidak ada yang cocok)", 22 + 3 + 10 + 5 + 9, false);
            tbl_end();
        }
        tbl_border(KW, 4);
        job->result_value = found;
        job->result = MART_RESULT_OK;
    } else if (job->operation == MART_JOB_CREATE) {
        if (add_barang_unlocked(job->text, job->price, job->stock)) {
            job->result = MART_RESULT_OK;
        } else {
            job->result = MART_RESULT_OUT_OF_MEMORY;
        }
    } else if (job->operation == MART_JOB_UPDATE) {
        Barang* item = find_barang_unlocked(job->id);
        if (!item) {
            job->result = MART_RESULT_NOT_FOUND;
        } else {
            copy_item_name(item->nama, job->text);
            item->harga = job->price;
            item->stok = job->stock;
            job->result = MART_RESULT_OK;
        }
    } else if (job->operation == MART_JOB_DELETE) {
        Barang* previous = NULL;
        Barang* item = head_barang;
        while (item && item->id != job->id) {
            previous = item;
            item = item->next;
        }
        if (!item) {
            job->result = MART_RESULT_NOT_FOUND;
        } else {
            if (previous) previous->next = item->next;
            else head_barang = item->next;
            kfree(item);
            job->result = MART_RESULT_OK;
        }
    } else if (job->operation == MART_JOB_BUY) {
        Barang* item = find_barang_unlocked(job->id);
        if (!item) {
            job->result = MART_RESULT_NOT_FOUND;
        } else if (item->stok < job->quantity) {
            job->result = MART_RESULT_OUT_OF_STOCK;
        } else if (item->harga > 0 && job->quantity > 2147483647 / item->harga) {
            job->result = MART_RESULT_TOTAL_OVERFLOW;
        } else {
            item->stok -= job->quantity;
            job->price = item->harga;
            job->result_value = item->harga * job->quantity;
            copy_item_name(job->text, item->nama);
            if (vfs_update("struk.txt", item->nama))
                kprint("[VFS] struk.txt diperbarui.\n");
            else
                kprint("[VFS] Gagal memperbarui struk.txt.\n");
            job->result = MART_RESULT_OK;
        }
    }

    mutex_unlock(&inventory_mutex);
    return job->result == MART_RESULT_OK;
}

static bool run_mart_job(MartJob* job, const char* job_type) {
    int tid = thread_create_with_context(job_type, job_type, mart_job_entry, job, sizeof(*job));
    if (tid < 0) {
        kprint("[THREAD ERROR] Slot thread penuh atau konteks pekerjaan tidak valid; operasi tidak dijalankan.\n");
        return false;
    }
    MartJob completed;
    if (!thread_join(tid, &completed, sizeof(completed))) {
        kprint("[THREAD ERROR] Gagal menunggu hasil TID "); kprint_int(tid); kprint(".\n");
        return false;
    }
    *job = completed;
    return job->result == MART_RESULT_OK;
}

void cmd_list_barang(void) {
    MartJob job = { 0 };
    job.operation = MART_JOB_LIST;
    if (!run_mart_job(&job, "MART_READ")) {
        kprint("[MART_READ] Pekerjaan baca katalog gagal.\n");
    }
}

void cmd_cari_barang(const char* keyword) {
    MartJob job = { 0 };
    size_t length = keyword ? strlen(keyword) : 0;
    if (length == 0 || length >= sizeof(job.text)) {
        kprint("[ERROR] Kata kunci pencarian tidak valid.\n");
        return;
    }
    job.operation = MART_JOB_SEARCH;
    strcpy(job.text, keyword);
    if (!run_mart_job(&job, "MART_READ")) {
        kprint("[MART_READ] Pekerjaan pencarian gagal.\n");
    }
}

bool cmd_tambah_barang(const char* name, int price, int stock) {
    if (current_role != ROLE_MANAGER) {
        term_set_color(12, 0);
        kprint("[ACCESS DENIED] Hanya MANAGER yang boleh menambah barang! (Ketik 'login manager')\n");
        term_set_color(15, 0);
        return false;
    }
    if (!name || !name[0] || strlen(name) >= sizeof(((Barang*)0)->nama) || price < 0 || stock < 0) {
        kprint("[ERROR] Nama, harga, atau stok tidak valid.\n");
        return false;
    }
    MartJob job = { 0 };
    job.operation = MART_JOB_CREATE;
    job.price = price;
    job.stock = stock;
    strcpy(job.text, name);
    if (!run_mart_job(&job, "MART_CREATE")) {
        if (job.result == MART_RESULT_OUT_OF_MEMORY)
            kprint("[ERROR] Out of Memory! Gagal menambah barang baru.\n");
        return false;
    }
    return true;
}

bool cmd_ubah_barang(int id, const char* name, int price, int stock) {
    if (current_role != ROLE_MANAGER) {
        kprint("[ACCESS DENIED] Hanya MANAGER yang boleh mengubah barang.\n");
        return false;
    }
    if (id <= 0 || !name || !name[0] || strlen(name) >= sizeof(((Barang*)0)->nama) ||
        price < 0 || stock < 0) {
        kprint("[ERROR] ID, nama, harga, atau stok tidak valid.\n");
        return false;
    }
    MartJob job = { 0 };
    job.operation = MART_JOB_UPDATE;
    job.id = id;
    job.price = price;
    job.stock = stock;
    strcpy(job.text, name);
    if (!run_mart_job(&job, "MART_UPDATE")) {
        if (job.result == MART_RESULT_NOT_FOUND)
            kprint("[INFO] Barang dengan ID tersebut tidak ditemukan.\n");
        return false;
    }
    kprint("[SUKSES] Data barang ID "); kprint_int(id); kprint(" berhasil diperbarui.\n");
    return true;
}

bool cmd_hapus_barang(int id) {
    if (current_role != ROLE_MANAGER) {
        term_set_color(12, 0);
        kprint("[ACCESS DENIED] Hanya MANAGER yang boleh menghapus barang!\n");
        term_set_color(15, 0);
        return false;
    }
    if (id <= 0) {
        kprint("[ERROR] ID barang tidak valid.\n");
        return false;
    }
    MartJob job = { 0 };
    job.operation = MART_JOB_DELETE;
    job.id = id;
    if (!run_mart_job(&job, "MART_DELETE")) {
        if (job.result == MART_RESULT_NOT_FOUND)
            kprint("[INFO] Barang dengan ID tersebut tidak ditemukan.\n");
        return false;
    }
    term_set_color(10, 0);
    kprint("[SUKSES] Barang ID "); kprint_int(id); kprint(" dihapus & memori dibebaskan (kfree).\n");
    term_set_color(15, 0);
    return true;
}

void cmd_beli_barang(int id, int quantity) {
    if (id <= 0 || quantity <= 0) {
        kprint("[KASIR] ID dan jumlah harus lebih besar dari nol.\n");
        return;
    }
    MartJob job = { 0 };
    job.operation = MART_JOB_BUY;
    job.id = id;
    job.quantity = quantity;
    if (!run_mart_job(&job, "MART_BUY")) {
        if (job.result == MART_RESULT_NOT_FOUND)
            kprint("[KASIR] ID Barang tidak ditemukan.\n");
        else if (job.result == MART_RESULT_OUT_OF_STOCK)
            kprint("[KASIR] Stok tidak mencukupi!\n");
        else if (job.result == MART_RESULT_TOTAL_OVERFLOW)
            kprint("[KASIR] Total transaksi terlalu besar.\n");
        return;
    }
    kprint("[STRUK] Terjual: "); kprint(job.text);
    kprint(" x"); kprint_int(quantity);
    kprint(" = Rp "); kprint_int(job.result_value); kprint("\n");
}