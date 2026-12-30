function(noza_prepare_webview2)
    # Only unpack the native SDK artifacts. Never run NuGet build targets.
    set(sdk "${CMAKE_BINARY_DIR}/webview2")
    set(version 1.0.2903.40)
    file(MAKE_DIRECTORY "${sdk}")
    file(DOWNLOAD
        "https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/${version}/microsoft.web.webview2.${version}.nupkg"
        "${sdk}/sdk.zip"
        EXPECTED_HASH SHA256=ef128016dd1e51c59178c827ed5b8aa3322c57afa8675d930f8109505542ad74
        TLS_VERIFY ON)
    file(ARCHIVE_EXTRACT INPUT "${sdk}/sdk.zip" DESTINATION "${sdk}"
        PATTERNS LICENSE.txt build/native/include/WebView2.h build/native/x64/WebView2Loader.dll)
    configure_file("${sdk}/build/native/x64/WebView2Loader.dll" "${CMAKE_BINARY_DIR}/WebView2Loader.dll" COPYONLY)

    # MinGW cannot infer __uuidof from the SDK's MSVC MIDL declarations.
    file(READ "${sdk}/build/native/include/WebView2.h" header)
    set(ids "")
    foreach(interface IN ITEMS CreateCoreWebView2EnvironmentCompletedHandler
            CreateCoreWebView2ControllerCompletedHandler NavigationStartingEventHandler
            NavigationCompletedEventHandler DocumentTitleChangedEventHandler SourceChangedEventHandler
            HistoryChangedEventHandler _13 Profile2 ClearBrowsingDataCompletedHandler)
        string(REGEX MATCH "MIDL_INTERFACE\\(\"([0-9a-fA-F-]+)\"\\)[ \r\n]+ICoreWebView2${interface} :" match "${header}")
        if(NOT match)
            message(FATAL_ERROR "Missing WebView2 interface: ${interface}")
        endif()
        string(APPEND ids "template<> inline const GUID iid<ICoreWebView2${interface}> = QUuid(QStringLiteral(\"${CMAKE_MATCH_1}\"));\n")
    endforeach()
    file(CONFIGURE OUTPUT "${sdk}/webview2_ids.h" CONTENT "${ids}")
endfunction()
noza_prepare_webview2()
