#pragma once
// Synthetic UE4 tagged exports. No game assets or external loaders needed.
#include "../tools/Cooked.h"
#include <algorithm>

namespace {
using cooked::Bytes;
using cooked::Get;
using cooked::Set;
struct Fixture {
    std::vector<std::string> names;
    Bytes body;

    void Word(uint32_t value) {
        body.resize(body.size()+4);
        Set(body,body.size()-4,value);
    }
    uint32_t Index(const std::string& name) {
        auto it=std::find(names.begin(),names.end(),name);
        if (it!=names.end()) return static_cast<uint32_t>(it-names.begin());
        names.push_back(name);
        return static_cast<uint32_t>(names.size()-1);
    }
    void Name(const std::string& name) { Word(Index(name)); Word(0); }
    size_t Tag(const std::string& key,const std::string& type) {
        Name(key);
        Name(type+"Property");
        size_t size=body.size();
        Word(0);
        Word(0);
        return size;
    }
    static std::string Member(const std::string& key) {
        return key+"_1_00000000000000000000000000000000";
    }
    void Text(const std::string& key,const std::string& value) {
        auto size=Tag(Member(key),"Str");
        body.push_back(0);
        Word(static_cast<uint32_t>(value.size()+1));
        body.insert(body.end(),value.begin(),value.end());
        body.push_back(0);
        Set(body,size,value.size()+5);
    }
    void Option(const std::string& name,int kind) {
        Name(name);
        Text("Label",name+" label");
        auto type=Tag(Member("ConfigType"),"Byte");
        Name("UDE_ModConfigType");
        body.push_back(0);
        Name("UDE_ModConfigType::NewEnumerator"+std::to_string(kind));
        Set(body,type,8);
        Tag(Member("DefaultBool"),"Bool");
        body.push_back(1);
        body.push_back(0);
        auto integer=Tag(Member("DefaultInt"),"Int");
        body.push_back(0);
        Word(37);
        Set(body,integer,4);
        auto number=Tag(Member("DefaultFloat"),"Float");
        body.push_back(0);
        Word(0x40a00000); // 5.0
        Set(body,number,4);
        Text("DefaultString","text");
        Name("None");
    }
    Bytes Export(const std::string& object) {
        auto native=Tag("NativeClass","Object");
        body.push_back(0);
        Word(0xffffffff);
        Set(body,native,4);
        Name("None");
        Word(0);

        Bytes bytes(64);
        Set(bytes,0,Index("/Demo/MetaData/"+object));
        auto objectId=Index(object);
        for (auto& name : names) {
            bytes.push_back(0);
            bytes.push_back(static_cast<uint8_t>(name.size()));
            bytes.insert(bytes.end(),name.begin(),name.end());
        }
        Set(bytes,24,64);
        Set(bytes,28,bytes.size()-64);
        Set(bytes,32,bytes.size());
        Set(bytes,36,(names.size()+1)*8);
        bytes.resize(bytes.size()+(names.size()+1)*8);
        auto entry=bytes.size();
        bytes.resize(entry+72+24+4);
        Set(bytes,40,entry);
        Set(bytes,44,entry);
        Set(bytes,48,entry+72);
        Set(bytes,52,entry+72+24);
        Set(bytes,56,4);
        Set(bytes,entry+8,body.size(),8);
        Set(bytes,entry+16,objectId);
        bytes.insert(bytes.end(),body.begin(),body.end());
        return bytes;
    }
    Bytes Meta() {
        auto tag=Tag("MetaData","Struct");
        Name("UDS_ModMetaData");
        body.resize(body.size()+17);
        auto start=body.size();
        Text("FriendlyName","Demo");
        Text("VersionName","1.1");
        Text("Description","Independent fixture");
        Text("CreatedBy","Developer");
        Name("None");
        Set(body,tag,body.size()-start);
        return Export("DA_ModMetaData");
    }
    Bytes Config(int lastKind=3,bool duplicate=false) {
        auto tag=Tag("ModConfiguration","Map");
        Name("NameProperty");
        Name("StructProperty");
        body.push_back(0);
        auto start=body.size();
        Word(0);
        Word(4);
        Option("Switch",0);
        Option("Count",1);
        Option("Speed",2);
        Option(duplicate ? "Speed" : "Message",lastKind);
        Set(body,tag,body.size()-start);
        return Export("DA_ModConfig");
    }
};
}
