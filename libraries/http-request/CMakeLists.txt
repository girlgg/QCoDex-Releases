add_library(qcodex_http_request STATIC src/http.cpp src/transport.cpp src/budget.cpp src/file_transfer.cpp)
add_library(QCoDex::HttpRequest ALIAS qcodex_http_request)
target_include_directories(qcodex_http_request PUBLIC include)
target_link_libraries(qcodex_http_request PUBLIC QCoDex::DiagnosticContracts QCoDex::Delegates
    PRIVATE QCoDex::Jobs QCoDex::Io QCoDex::Serialization QCoDex::LocalizationContracts winhttp)
