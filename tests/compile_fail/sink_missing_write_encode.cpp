#include "qoipp.hpp"

struct Sink {};

int main() {
    qoipp::encoder<Sink> enc = qoipp::encode_begin(qoipp::desc{1, 1, 3, 0}, Sink());
    (void)enc;
    return 0;
}
