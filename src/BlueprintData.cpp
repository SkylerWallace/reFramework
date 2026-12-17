#include "BlueprintData.h"
#include "../tools/Cooked.h"

#include <charconv>
#include <cmath>
#include <cstring>
#include <set>

namespace settings::mcm {
namespace {
using cooked::Bytes;
using cooked::Get;

void Require(bool condition) {
    if (!condition) throw std::runtime_error("Unsupported Blueprint data layout");
}

// Only the tagged, single-export UE4 Zen packages seen in these plugins.
// The serial offset refers to the pre-conversion package. The Zen export
// data follows the graph, with an independently checked length.
struct Package {
    std::vector<std::string> names;
    std::string object;
    size_t start{};

    explicit Package(const Bytes& b) {
        Require(b.size()>=64 && b.size()<=1024*1024 && !(Get(b,16)&8192));
        const auto entry=Get(b,44), bundles=Get(b,48), graph=Get(b,52);
        start=graph+Get(b,56);
        Require(entry+72==bundles && bundles<graph && start<b.size() &&
                Get(b,entry+8,8)==b.size()-start);
        size_t at=Get(b,24);
        const auto end=at+Get(b,28), hashes=Get(b,32), size=Get(b,36);
        Require(at==64 && end<=hashes && hashes+size<=Get(b,40) && Get(b,40)<=entry &&
                size%8==0 && size>=16 && size<=4097*8);
        for (size_t i=1;i<size/8;++i) {
            const auto n=Get(b,at,2,true);
            at+=2;
            Require(n && n<=1024 && at+n<=end);
            names.emplace_back(reinterpret_cast<const char*>(b.data()+at),n);
            Require(names.back().find('\0')==std::string::npos);
            at+=n;
        }
        Require(at==end && !Get(b,4) && !Get(b,entry+20));
        object=names.at(Get(b,entry+16));
        Require(object=="DA_ModConfig" || object=="DA_ModMetaData");
        const auto& path=names.at(Get(b,0));
        Require(path.size()>1 && path.front()=='/' && path.find('/',1)!=path.npos &&
                path.substr(path.find('/',1))=="/MetaData/"+object);
    }
};

// A nested reader cannot pass its property's declared end, even when
// subsequent properties contain bytes that would look like a valid value.
struct Reader {
    const Bytes& b;
    const std::vector<std::string>& names;
    size_t pos,end;

    size_t Take(size_t count) {
        Require(count<=end-pos);
        pos+=count;
        return pos-count;
    }
    uint32_t Word() { return static_cast<uint32_t>(Get(b,Take(4))); }
    uint8_t Byte() { return b[Take(1)]; }
    const std::string& Name() {
        auto index=Word();
        Require(!Word());
        return names.at(index);
    }
    std::wstring Text() {
        const auto count=static_cast<int32_t>(Word());
        if (!count) return {};
        Require(count>=-4097 && count<=4097);
        const auto width=count<0 ? 2u : 1u;
        const auto length=count<0 ? -count : count;
        std::wstring text;
        bool needsLow=false;
        for (int i=0;i<length;++i) {
            const auto c=static_cast<wchar_t>(Get(b,Take(width),width));
            Require((c==0)==(i==length-1) && needsLow==(c>=0xdc00 && c<=0xdfff));
            needsLow=c>=0xd800 && c<=0xdbff;
            if (c) text+=c;
        }
        return text;
    }

    // The name has already been consumed. Only scalar array indices and
    // fields without optional property GUIDs occur in the supported data.
    Reader Value(const char* type, bool* boolean=nullptr) {
        Require(Name()==type);
        const auto n=Word();
        Require(!Word());
        if (boolean) {
            const auto bit=Byte();
            Require(bit<=1 && !n);
            *boolean=bit!=0;
        } else if (!std::strcmp(type,"ByteProperty")) {
            Require(Name()=="UDE_ModConfigType");
        } else if (!std::strcmp(type,"MapProperty")) {
            Require(Name()=="NameProperty" && Name()=="StructProperty");
        } else if (!std::strcmp(type,"StructProperty")) {
            Require(Name()=="UDS_ModMetaData");
            Take(16); // struct GUID
        } else if (!std::strcmp(type,"ArrayProperty")) {
            Require(Name()=="StructProperty");
        }
        Require(!Byte());
        auto offset=Take(n);
        return {b,names,offset,offset+n};
    }
    void Finish() const { Require(pos==end); }
};

// User-defined Blueprint structs store their member names with a numeric
// suffix and a GUID. Property types and value sizes are checked separately.
std::string Member(const std::string& name) {
    auto first=name.find('_'), last=name.rfind('_');
    Require(first!=name.npos && last>first+1 && name.size()-last==33 &&
            name.find_first_not_of("0123456789",first+1)==last &&
            name.find_first_not_of("0123456789ABCDEFabcdef",last+1)==name.npos);
    return name.substr(0,first);
}

std::wstring StringValue(Reader& reader) {
    auto value=reader.Value("StrProperty");
    auto text=value.Text();
    value.Finish();
    return text;
}

BlueprintOption Option(Reader& map) {
    BlueprintOption out;
    const auto& id=map.Name();
    Require(id.size()<=128 && id!="None");
    for (unsigned char c : id) { Require(c>=32 && c<127); out.id+=c; }
    Require(Member(map.Name())=="Label");
    out.label=StringValue(map);
    Require(!out.label.empty() && out.label.size()<=128 && Member(map.Name())=="ConfigType");
    auto type=map.Value("ByteProperty");
    const auto& kind=type.Name();
    type.Finish();
    Require(Member(map.Name())=="DefaultBool");
    bool toggle{};
    map.Value("BoolProperty",&toggle).Finish();
    Require(Member(map.Name())=="DefaultInt");
    auto integer=map.Value("IntProperty");
    const int32_t number=static_cast<int32_t>(integer.Word());
    integer.Finish();
    Require(Member(map.Name())=="DefaultFloat");
    auto scalar=map.Value("FloatProperty");
    auto bits=scalar.Word();
    scalar.Finish();
    float decimal{};
    std::memcpy(&decimal,&bits,sizeof decimal);
    Require(std::isfinite(decimal) && Member(map.Name())=="DefaultString");
    auto text=StringValue(map);
    Require(map.Name()=="None");
    if (kind=="UDE_ModConfigType::NewEnumerator0") {
        out.kind=BlueprintKind::Boolean;
        out.value=toggle ? L"On" : L"Off";
    } else if (kind=="UDE_ModConfigType::NewEnumerator1") {
        out.kind=BlueprintKind::Integer;
        out.value=std::to_wstring(number);
    }
    else if (kind=="UDE_ModConfigType::NewEnumerator2") {
        out.kind=BlueprintKind::Float;
        char buffer[48];
        auto result=std::to_chars(buffer,buffer+sizeof buffer,decimal);
        Require(result.ec==std::errc{});
        for (auto p=buffer;p<result.ptr;++p) out.value+=*p;
    } else if (kind=="UDE_ModConfigType::NewEnumerator3") {
        out.kind=BlueprintKind::String;
        out.value=text;
    }
    else Require(false);
    return out;
}

void ReadOptions(Reader map, BlueprintData& out) {
    Require(!map.Word()); // no removed keys
    const auto count=map.Word();
    Require(count<=128);
    std::set<std::wstring> ids;
    for (uint32_t i=0;i<count;++i) {
        auto item=Option(map);
        Require(ids.insert(item.id).second);
        out.options.push_back(std::move(item));
    }
    map.Finish();
}

void ReadMeta(Reader meta, BlueprintData& out) {
    std::set<std::string> seen;
    std::wstring semver;
    for (;;) {
        const auto& key=meta.Name();
        if (key=="None") break;
        auto member=Member(key);
        Require(seen.insert(member).second);
        if (member=="FriendlyName") out.name=StringValue(meta);
        else if (member=="VersionName") out.version=StringValue(meta);
        else if (member=="Description") out.description=StringValue(meta);
        else if (member=="CreatedBy") out.author=StringValue(meta);
        else if (member=="SemVersion") semver=StringValue(meta);
        else if (member=="Thumbnail" || member=="Version") {
            auto value=meta.Value(member=="Version" ? "IntProperty" : "ObjectProperty");
            value.Word();
            value.Finish();
        } else if (member=="Plugins") {
            // This is display data only. Never infer a dependency from
            // the opaque struct array or load referenced objects.
            auto array=meta.Value("ArrayProperty");
            Require(array.Word()<=128);
        } else Require(false);
    }
    meta.Finish();
    Require(!out.name.empty());
    if (out.version.empty()) out.version=semver;
}
}

bool ReadBlueprintData(const std::vector<uint8_t>& asset, BlueprintData& data) noexcept {
    try {
        Package p(asset);
        Reader reader{asset,p.names,p.start,asset.size()};
        BlueprintData result;
        auto key=reader.Name();
        if (p.object=="DA_ModMetaData") {
            Require(key=="MetaData");
            ReadMeta(reader.Value("StructProperty"),result);
            key=reader.Name();
        } else if (key=="ModConfiguration") {
            ReadOptions(reader.Value("MapProperty"),result);
            key=reader.Name();
        }
        Require(key=="NativeClass");
        auto native=reader.Value("ObjectProperty");
        native.Word();
        native.Finish();
        Require(reader.Name()=="None" && !reader.Word());
        reader.Finish();
        if (p.object=="DA_ModConfig") {
            const auto& path=p.names.at(Get(asset,0));
            std::wstring plugin(path.begin()+1,path.begin()+path.find('/',1));
            data.configPlugin=std::move(plugin);
            data.options=std::move(result.options);
        }
        else {
            result.options=std::move(data.options);
            result.configPlugin=std::move(data.configPlugin);
            data=std::move(result);
        }
        return true;
    } catch (...) { return false; }
}
}
