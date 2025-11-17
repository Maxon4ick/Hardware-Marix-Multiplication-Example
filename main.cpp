#include <cstdlib>
#include <cstring>
#include <thread>
#include <chrono>
#include <memory>
#include <vector>
#include <stdexcept>
#include <iostream>
#include <algorithm>


// ============================================================================
// DATA TRANSFER PIPELINE
// ============================================================================

// ВНЕШНЯЯ ПАМЯТЬ (External Memory)
// ┌─────────────────────────────────────────┐
// │                DDR RAM                  │
// │  ┌─────────────┐  ┌─────────────┐       │
// │  │   Matrix A  │  │   Matrix B  │       │
// │  │             │  │             │       │
// │  └─────────────┘  └─────────────┘       │
// └─────────────────────────────────────────┘
//         ↓                       ↓
//     [Bulk Transfer]        [Bulk Transfer]
//         ↓                       ↓
// ┌──────────────────────────────────────────┐
// │           GLOBAL CACHE                   │
// │  ┌─────────────┐  ┌─────────────┐        │
// │  │   A Data    │  │   B Data    │        │
// │  │             │  │             │        │
// │  └─────────────┘  └─────────────┘        │
// │                                          │
// │  ┌─────────────────────────────────────┐ │
// │  │           C Result Area             │ │
// │  │                                     │ │
// │  └─────────────────────────────────────┘ │
// └──────────────────────────────────────────┘
//         ↓              ↓              ↓
//   [Block Transfer] [Block Transfer] [Accumulate]
//         ↓              ↓              ↓
// ┌─────────────────────────────────────────┐
// │            LOCAL CACHE                  │
// │  ┌─────────┐  ┌─────────┐  ┌─────────┐  │
// │  │ A Block │  │ B Block │  │ C Block │  │
// │  │         │  │         │  │         │  │
// │  └─────────┘  └─────────┘  └─────────┘  │
// └─────────────────────────────────────────┘
//         ↓              ↓              ↓
//   [Read Port]     [Read Port]    [Write Port]
//         ↓              ↓              ↓
// ┌──────────────────────────────────────────┐
// │           COMPUTE UNITS                  │
// │  ┌─────────────────────────────────────┐ │
// │  │         MULTIPLY-ACCUMULATE         │ │
// │  │                                     │ │
// │  │                                     │ │
// │  └─────────────────────────────────────┘ │
// └──────────────────────────────────────────┘
//                         ↓
//                    [Write Back]
//                         ↓
// ┌──────────────────────────────────────────┐
// │            LOCAL CACHE                   │
// │  ┌─────────────────────────────────────┐ │
// │  │       Accumulated C Result          │ │
// │  │                                     │ │
// │  └─────────────────────────────────────┘ │
// └──────────────────────────────────────────┘
//                         ↓
//                     [Output]


// ============================================================================
// DATA TRANSFER PIPELINE
// ============================================================================

// Global cache
template <typename T>
class GlobalCache {
private:
    T* memoryPtr{nullptr};
    size_t totalSize{0};
    size_t usedSize{0};

public:
    GlobalCache(size_t memorySize = 1024 * 1024) {
        memoryPtr = (T*)malloc(memorySize * sizeof(T));
        totalSize = memorySize;
        usedSize = 0;
    }

    ~GlobalCache() {
        if (memoryPtr) {
            free(memoryPtr);
        }
    }

    GlobalCache(const GlobalCache&) = delete;
    GlobalCache& operator=(const GlobalCache&) = delete;

    // Allocate memory in global cache
    T* allocate(size_t size) {
        if (usedSize + size > totalSize) {
            return nullptr;
        }
        T* ptr = memoryPtr + usedSize;
        usedSize += size;
        return ptr;
    }

    // Copy data to global cache
    void copyToGlobal(const T* inputData, size_t copySize, size_t offset = 0) {
        if (offset + copySize > totalSize) {
            throw std::runtime_error("Not enough space in global cache");
        }
        memcpy(memoryPtr + offset, inputData, copySize * sizeof(T));
        
        
        if (offset + copySize > usedSize) {
            usedSize = offset + copySize;
        }
    }

    // Read from global cache (with delay)
    const T* getDataPointer(size_t offset = 0) const {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (offset < totalSize) {
            return memoryPtr + offset;
        }
        return nullptr;
    }

    T* getDataPointer(size_t offset = 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (offset < totalSize) {
            return memoryPtr + offset;
        }
        return nullptr;
    }

    size_t getTotalSize() const { return totalSize; }
    size_t getUsedSize() const { return usedSize; }
};

// Local cache can load data only from GlobalCache
template <typename T>
class LocalCache {
private:
    T* memoryPtr{nullptr};
    size_t capacity{0};
    size_t used{0};

public:
    LocalCache(size_t cacheSize = 64 * 1024) {
        memoryPtr = (T*)malloc(cacheSize * sizeof(T));
        capacity = cacheSize;
        used = 0;
    }

    ~LocalCache() {
        if (memoryPtr) {
            free(memoryPtr);
        }
    }

    LocalCache(const LocalCache&) = delete;
    LocalCache& operator=(const LocalCache&) = delete;

    // Allocate memory in local cache
    T* allocate(size_t size) {
        if (used + size > capacity) {
            return nullptr;
        }
        T* ptr = memoryPtr + used;
        used += size;
        return ptr;
    }

    // Load data from GlobalCache to LocalCache
    T* loadFromGlobal(const GlobalCache<T>& globalCache, size_t globalOffset, size_t size) {
        T* localPtr = allocate(size);
        if (!localPtr) {
            return nullptr;
        }
        
        const T* globalPtr = globalCache.getDataPointer(globalOffset);
        if (globalPtr && size > 0) {
            memcpy(localPtr, globalPtr, size * sizeof(T));
            return localPtr;
        }
        return nullptr;
    }

    // Get pointer to data
    T* getDataPointer(size_t offset = 0) {
        if (offset < capacity) {
            return memoryPtr + offset;
        }
        return nullptr;
    }

    const T* getDataPointer(size_t offset = 0) const {
        if (offset < capacity) {
            return memoryPtr + offset;
        }
        return nullptr;
    }

    void clear() {
        used = 0;
    }

    size_t getFreeSpace() const { return capacity - used; }
    size_t getCapacity() const { return capacity; }
    size_t getUsedSize() const { return used; }

    // Check if memory belongs to this cache
    bool isMemoryFromThisCache(const T* ptr) const {
        if (!ptr || !memoryPtr) return false;
        return (ptr >= memoryPtr && ptr < memoryPtr + capacity);
    }
};

// Matrix class uses memory from local cache
template <typename T>
class Matrix {
private:
    T* data{nullptr};
    size_t rows{0};
    size_t cols{0};
    LocalCache<T>* ownerCache{nullptr};

public:
    // Constructor for matrix in local memory
    Matrix(T* memory, size_t rows, size_t cols, LocalCache<T>& owner) 
        : data(memory), rows(rows), cols(cols), ownerCache(&owner) {
        if (!memory) {
            throw std::invalid_argument("Memory pointer cannot be null");
        }
        if (!ownerCache->isMemoryFromThisCache(memory)) {
            throw std::invalid_argument("Memory does not belong to the specified cache");
        }
    }

    ~Matrix() {
        // Memory is managed by caches, so don't free here
    }

    Matrix(const Matrix&) = delete;
    Matrix& operator=(const Matrix&) = delete;

    Matrix(Matrix&& other) noexcept 
        : data(other.data), rows(other.rows), cols(other.cols), ownerCache(other.ownerCache) {
        other.data = nullptr;
        other.rows = 0;
        other.cols = 0;
        other.ownerCache = nullptr;
    }

    Matrix& operator=(Matrix&& other) noexcept {
        if (this != &other) {
            data = other.data;
            rows = other.rows;
            cols = other.cols;
            ownerCache = other.ownerCache;
            other.data = nullptr;
            other.rows = 0;
            other.cols = 0;
            other.ownerCache = nullptr;
        }
        return *this;
    }

    T* getData() { return data; }
    const T* getData() const { return data; }
    size_t getRows() const { return rows; }
    size_t getCols() const { return cols; }
    size_t getSize() const { return rows * cols; }
    LocalCache<T>* getOwnerCache() const { return ownerCache; }

    // Check if matrix is in the specified local cache
    bool isInLocalCache(const LocalCache<T>& cache) const {
        return ownerCache == &cache && ownerCache->isMemoryFromThisCache(data);
    }

    T& operator()(size_t row, size_t col) {
        return data[row * cols + col];
    }

    const T& operator()(size_t row, size_t col) const {
        return data[row * cols + col];
    }

    // Fill matrix with value
    void fill(T value) {
        for (size_t i = 0; i < rows * cols; ++i) {
            data[i] = value;
        }
    }

    // Print matrix (for debugging)
    void print(const std::string& name, size_t maxRows = 5, size_t maxCols = 5) const {
        std::cout << name << " (" << rows << "x" << cols << "):" << std::endl;
        for (size_t i = 0; i < std::min(rows, maxRows); ++i) {
            for (size_t j = 0; j < std::min(cols, maxCols); ++j) {
                std::cout << this->operator()(i, j) << " ";
            }
            std::cout << std::endl;
        }
    }
};

// Manager for creating matrices in LocalCache
template <typename T>
class MemoryManager {
private:
    LocalCache<T>& localCache;

public:
    MemoryManager(LocalCache<T>& cache) : localCache(cache) {}

    // Load matrix from GlobalCache to LocalCache
    Matrix<T> loadMatrixFromGlobal(const GlobalCache<T>& globalCache, 
                                  size_t globalOffset, 
                                  size_t rows, 
                                  size_t cols) {
        size_t requiredSize = rows * cols;
        
        T* localMemory = localCache.loadFromGlobal(globalCache, globalOffset, requiredSize);
        if (!localMemory) {
            throw std::runtime_error("Failed to load matrix from global cache to local cache");
        }
        
        return Matrix<T>(localMemory, rows, cols, localCache);
    }

    // Create matrix in local cache
    Matrix<T> createMatrix(size_t rows, size_t cols, T value = T()) {
        size_t requiredSize = rows * cols;
        
        T* localMemory = localCache.allocate(requiredSize);
        if (!localMemory) {
            throw std::runtime_error("Not enough space in local cache");
        }

        // Initialize memory
        for (size_t i = 0; i < requiredSize; ++i) {
            localMemory[i] = value;
        }
        
        return Matrix<T>(localMemory, rows, cols, localCache);
    }
};

// Matrix multiplication class that works ONLY with local matrices
template <typename T>
class MatrixMultiplication {
public:
    MatrixMultiplication() = default;

    // Main method accepts matrices from local cache
    void calculate(const Matrix<T>& left, 
                   const Matrix<T>& right, 
                   Matrix<T>& result) {
        
        LocalCache<T>* cache = left.getOwnerCache();
        if (!cache) {
            throw std::invalid_argument("Left matrix has no owner cache");
        }
        
        if (!right.isInLocalCache(*cache)) {
            throw std::invalid_argument("Right matrix is not in the same local cache");
        }
        
        if (!result.isInLocalCache(*cache)) {
            throw std::invalid_argument("Result matrix is not in the same local cache");
        }

        if (left.getCols() != right.getRows()) {
            throw std::invalid_argument("Matrix dimensions don't match for multiplication");
        }

        if (result.getRows() != left.getRows() || result.getCols() != right.getCols()) {
            throw std::invalid_argument("Result matrix has wrong dimensions");
        }

        size_t m = left.getRows();
        size_t n = left.getCols();
        size_t p = right.getCols();

        // Zero out result
        result.fill(T(0));

        // Matrix multiplication
        for (size_t i = 0; i < m; ++i) {
            for (size_t k = 0; k < n; ++k) {
                T a_val = left(i, k);
                for (size_t j = 0; j < p; ++j) {
                    result(i, j) += a_val * right(k, j);
                }
            }
        }
    }

    void operator()(const Matrix<T>& left, 
                    const Matrix<T>& right, 
                    Matrix<T>& result) {
        calculate(left, right, result);
    }
};

// Usage example
int main() {

    // Create caches
    GlobalCache<float> globalCache(1024 * 1024);
    LocalCache<float> localCache(64 * 1024);

    // Create memory manager for this local cache
    MemoryManager<float> memoryManager(localCache);

    // Create test data
    const size_t size = 32;
    std::vector<float> matrixDataA(size * size, 1.0f); // All elements = 1.0
    std::vector<float> matrixDataB(size * size, 2.0f); // All elements = 2.0
        
    std::cout << "Copying data to global cache..." << std::endl;
        
    // Load data to GlobalCache
    globalCache.copyToGlobal(matrixDataA.data(), matrixDataA.size(), 0);
    globalCache.copyToGlobal(matrixDataB.data(), matrixDataB.size(), size * size);

        std::cout << "Global cache usage: " << globalCache.getUsedSize() << "/" 
                  << globalCache.getTotalSize() << std::endl;
        std::cout << "Expected global usage: " << (2 * size * size) << std::endl;

        std::cout << "Creating matrices in local cache..." << std::endl;

    // Create matrices in the SAME local cache via factory
    auto A = memoryManager.loadMatrixFromGlobal(globalCache, 0, size, size);
    auto B = memoryManager.loadMatrixFromGlobal(globalCache, size * size, size, size);
    auto C = memoryManager.createMatrix(size, size, 0.0f);

        std::cout << "Local cache usage: " << localCache.getUsedSize() << "/" 
                  << localCache.getCapacity() << std::endl;
        std::cout << "Expected local usage: " << (3 * size * size) << std::endl;

        // Check belonging to the same cache
        std::cout << "A in local cache: " << A.isInLocalCache(localCache) << std::endl;
        std::cout << "B in local cache: " << B.isInLocalCache(localCache) << std::endl;
        std::cout << "C in local cache: " << C.isInLocalCache(localCache) << std::endl;

        // Check data in matrices
        A.print("Matrix A", 3, 3);
        B.print("Matrix B", 3, 3);
        C.print("Matrix C", 3, 3);

        std::cout << "A[0,0] = " << A(0, 0) << " (expected: 1.0)" << std::endl;
        std::cout << "B[0,0] = " << B(0, 0) << " (expected: 2.0)" << std::endl;
        std::cout << "C[0,0] = " << C(0, 0) << " (expected: 0.0)" << std::endl;

    // Create calculator
    MatrixMultiplication<float> matmul;

        // Perform multiplication
        std::cout << "Performing matrix multiplication..." << std::endl;
    matmul(A, B, C);

        // Check result
        C.print("Matrix C (after)", 3, 3);
        
        std::cout << "Result[0,0] = " << C(0, 0) << std::endl;
        std::cout << "Expected: " << size * 2.0f << std::endl;

        // Check other elements for confidence
        std::cout << "Result[10,10] = " << C(10, 10) << std::endl;
        std::cout << "Result[20,20] = " << C(20, 20) << std::endl;


    return 0;
}