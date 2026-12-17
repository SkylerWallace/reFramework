#include "Cooked.h"
#include <algorithm>
#include <iostream>
#include <set>

namespace cooked {
namespace {
using Value = std::vector<std::string>;
struct Column {
    std::string name;
    size_t offset, type;
    bool array;
    size_t Width() const {
        switch(type) {
            case 2: return 1;                   // uint8
            case 7: case 9: return 4;           // int32, float
            case 10: return 16;                 // frozen FString
            case 11: return 8;                  // name relocation
            default: throw std::runtime_error("Unsupported cooked field type");
        }
    }
    bool operator==(const Column& v) const {
        return name==v.name && type==v.type && offset==v.offset && array==v.array;
    }
};

// UE4.26 Zen, one resident Data Object export. Resolve schema and key
// names through its relocation table, never by cross-package name index.
class Image {
    Bytes prefix, memory, footer;
    size_t sizeField{}, exportEntry{}, payload{};
    std::map<size_t,std::string> fixes;

    size_t Pointer(size_t at, size_t bytes) const {
        const auto raw=Get(memory,at,8);
        // Frozen images deduplicate strings. The signed displacement
        // can refer back to a string shared with an earlier row.
        Check((raw&1)!=0, "Invalid relative pointer");
        const auto displacement=(static_cast<int64_t>(raw)-1)/2;
        Check(displacement>=-int64_t(at) && displacement<=int64_t(memory.size()),
              "Invalid relative displacement");
        auto pos=size_t(int64_t(at)+displacement);
        Bounds(memory,pos,bytes);
        return pos;
    }
    std::string Name(size_t at) const {
        auto it=fixes.find(at);
        if (it==fixes.end()) {
            Check(!Get(memory,at,8),"Unknown name encoding");
            return {};
        }
        return it->second;
    }
    size_t Count(size_t at) const {
        auto n=Get(memory,at+8);
        Check(n==Get(memory,at+12) && n<=65536,"Invalid array length");
        return n;
    }
    size_t Array(size_t at, size_t width) const {
        auto n=Count(at);
        if (!n) return 0;
        auto start=Pointer(at,n*width);
        Check(start>=payload,"Array points inside row data");
        return start;
    }
    std::string Atom(size_t at, size_t type, size_t width) const {
        if (type==11) return Name(at);
        if (type==10) {
            width=Count(at)*2;
            at=Array(at,2);
            if (width) Check(!Get(memory,at+width-2,2),"Unterminated FString");
        }
        Bounds(memory,at,width);
        return {reinterpret_cast<const char*>(memory.data()+at),width};
    }
    void StoreArray(size_t at, size_t count, size_t width) {
        Set(memory,at+8,count);
        Set(memory,at+12,count);
        if (!count) { Set(memory,at,0,8); return; }
        while (memory.size()%8) memory.push_back(0);
        Set(memory,at,2*(memory.size()-at)+1,8);
        Check(memory.size()+count*width<=32*1024*1024, "Merged table exceeds limit");
        memory.resize(memory.size()+count*width);
    }
    void StoreAtom(size_t at, const Column& c, const std::string& value) {
        if (c.type==10) {
            StoreArray(at,value.size()/2,2);
            at=Array(at,2);
        }
        Bounds(memory,at,value.size());
        std::copy(value.begin(),value.end(),memory.begin()+at);
    }

    void ReadNames(const Bytes& data, const std::string& table, size_t body) {
        size_t at=Get(data,24), end=at+Get(data,28);
        auto hashes=Get(data,36);
        Check(at==64 && end<=Get(data,32) && hashes>=16 && hashes%8==0 &&
              Get(data,32)+hashes<=Get(data,40) && hashes/8<=131072,"Invalid Zen name map");
        std::vector<std::string> names;
        for (size_t i=1; i<hashes/8; ++i) {
            auto length=Get(data,at,2,true);
            at+=2;
            Check(length && length<32768 && at+length<=end,"Unsupported Zen name encoding");
            names.emplace_back(reinterpret_cast<const char*>(data.data()+at),length);
            at+=length;
        }
        Check(names.at(Get(data,0))=="/Game/DataObject/Resident/"+table &&
              names.at(Get(data,exportEntry+16))==table,"Wrong resident Data Object");
        const auto groups=Get(footer,8);
        Check(groups<=131072 && !Get(footer,0,8),"Unexpected relocation format");
        size_t offset=12;
        for (size_t i=0; i<groups; ++i) {
            const auto index=Get(footer,offset), number=Get(footer,offset+4), n=Get(footer,offset+8);
            offset+=12;
            Check(index<names.size() && n && n<=memory.size()/4,"Invalid name group");
            std::string name=names[index];
            if (number) name+="_"+std::to_string(number-1);
            for (size_t j=0; j<n; ++j,offset+=4) {
                size_t location=Get(footer,offset);
                Bounds(memory,location,8);
                Check(location%4==0 && fixes.emplace(location,name).second,"Invalid name fixup");
            }
        }
        Check(footer.size()-offset<=15 && std::all_of(footer.begin()+offset,footer.end(),
            [](auto byte){return !byte;}),"Unexpected Data Object footer");
        Check(body+32==prefix.size(),"Invalid export prefix");
    }

public:
    std::map<std::string,size_t> rows;
    std::vector<Column> columns;
    bool unversioned{};
    Bytes imports, exportType, bundles;

    Image(const Bytes& data, const std::string& table) {
        exportEntry=Get(data,44);
        const auto body=Get(data,52)+Get(data,56);
        Check(exportEntry>=64 && exportEntry+72==Get(data,48) && Get(data,48)<=Get(data,52) &&
              body+32<=data.size() &&
              Get(data,exportEntry+8,8)==data.size()-body,"Expected one complete export");
        const auto importStart=Get(data,40);
        Check(importStart>=64 && importStart<=exportEntry,"Invalid import map");
        imports=Slice(data,importStart,exportEntry-importStart);
        exportType=Slice(data,exportEntry+24,48);
        bundles=Slice(data,Get(data,48),Get(data,52)-Get(data,48));
        unversioned=(Get(data,16)&8192)!=0;
        sizeField=body+(unversioned ? 6 : 12);
        const auto bytes=Get(data,sizeField);
        Check(bytes>=88 && bytes<=32*1024*1024 && body+32+bytes+12<=data.size(),"Bad image length");
        prefix=Slice(data,0,body+32);
        memory=Slice(data,body+32,bytes);
        footer=Slice(data,body+32+bytes,data.size()-body-32-bytes);
        ReadNames(data,table,body);
        const auto count=Count(0), fields=Count(56);
        Check(count && count==Count(72) && fields && fields<=256 &&
              Pointer(0,count*20)==88,"Invalid frozen table");
        auto spec=Pointer(56,fields*12);
        const auto start=Pointer(72,1);
        Check(88+count*20<=spec && spec+fields*12<=start,"Overlapping schema");
        size_t stride{};
        std::set<std::string> unique;
        for (size_t i=0; i<fields; ++i) {
            auto at=spec+12*i;
            auto name=Name(at);
            Check(!name.empty() && unique.insert(name).second,"Invalid property name");
            bool array=name.size()>=6 && name.compare(name.size()-6,6,"_Array")==0;
            Column col{name,stride,Get(memory,at+8),array};
            auto width=col.Width();
            stride+=array ? 16 : width;
            columns.push_back(col);
        }
        stride=(stride+7)&~size_t(7);
        static const std::map<std::string,size_t> known{
            {"CharaSpec",320},{"PlayerTable",288},{"PlayerParameter",24},{"BattlePlayerParameter",280}};
        Check(known.at(table)==stride,"Unknown cooked row layout");
        payload=start+stride*count;
        Bounds(memory,start,stride*count);
        std::set<size_t> indices;
        for (size_t i=0; i<count; ++i) {
            auto key=Name(88+20*i);
            auto index=Get(memory,96+20*i);
            Check(index<count && indices.insert(index).second && !key.empty() &&
                  rows.emplace(key,start+stride*index).second,"Invalid row map");
        }
    }

    Value Read(size_t row, const Column& c) const {
        size_t at=row+c.offset;
        auto width=c.Width();
        if (!c.array) return {Atom(at,c.type,width)};
        Value values;
        auto n=Count(at);
        auto first=Array(at,width);
        for (size_t i=0; i<n; ++i) values.push_back(Atom(first+i*width,c.type,width));
        return values;
    }

    void Write(size_t row, const Column& c, const Value& values) {
        // Never transplant package-local name references. The primary's
        // own name map and its offsets remain unchanged.
        Check(c.type!=11,"Secondary FName change needs a relocation-aware patch: "+c.name);
        auto at=row+c.offset;
        if (c.array) {
            StoreArray(at,values.size(),c.Width());
            at=Array(at,c.Width());
        }
        for (size_t i=0; i<values.size(); ++i) StoreAtom(at+i*c.Width(),c,values[i]);
    }

    Bytes Save() {
        while (memory.size()%16) memory.push_back(0);
        Set(prefix,sizeField,memory.size());
        Set(prefix,exportEntry+8,32+memory.size()+footer.size(),8);
        Bytes bytes=prefix;
        bytes.insert(bytes.end(),memory.begin(),memory.end());
        bytes.insert(bytes.end(),footer.begin(),footer.end());
        return bytes;
    }
};

void SameLayout(const Image& a, const Image& b) {
    Check(a.unversioned==b.unversioned,"Baseline and mod serialization differ");
    Check(a.columns==b.columns,"Different property schema");
    for (const auto& [key,offset] : a.rows) Check(b.rows.count(key)!=0,"Missing row "+key);
}
}

Bytes MergeTable(const std::string& name, const Bytes& baseline, const Bytes& primary,
                 const std::vector<Layer>& layers) {
    Image base(baseline,name), target(primary,name);
    SameLayout(base,target);
    Check(target.Save()==primary,"Primary did not round-trip");
    size_t applied{}, duplicates{}, carried{};
    for (const auto& [key,row] : base.rows)
        for (const auto& c : base.columns)
            if (base.Read(row,c)!=target.Read(target.rows.at(key),c)) ++carried;
    for (const auto& input : layers) {
        Image author(input.baseline,name), mod(input.mod,name);
        SameLayout(author,mod);
        // Both output containers will reference the primary export.
        // Their existing import dependencies and bundle commands must agree.
        Check(target.imports==mod.imports && target.exportType==mod.exportType &&
              target.bundles==mod.bundles,"Incompatible package dependencies");
        Check(author.columns==base.columns && mod.rows.size()==author.rows.size(),
              "Secondary schema or row additions need a manual patch");
        for (const auto& [key,row] : author.rows) for (const auto& c : author.columns) {
            auto original=author.Read(row,c);
            auto value=mod.Read(mod.rows.at(key),c);
            if (value==original) continue;
            auto where=name+" / "+key+" / "+c.name;
            Check(base.rows.count(key)!=0,"Removed row: "+where);
            auto destination=target.rows.at(key);
            auto current=target.Read(destination,c);
            if (value==current) { ++duplicates; continue; }
            if (original!=base.Read(base.rows.at(key),c) || current!=original)
                throw Conflict("Conflicting changes: "+where);
            target.Write(destination,c,value);
            Check(target.Read(destination,c)==value,"Failed to update "+where);
            std::cout<<"Applied "<<where<<"\n";
            ++applied;
        }
    }
    auto output=target.Save();
    Image verify(output,name);
    SameLayout(target,verify);
    for (const auto& [key,row] : target.rows)
        for (const auto& c : target.columns)
            Check(target.Read(row,c)==verify.Read(verify.rows.at(key),c),"Readback verification failed");
    std::cout<<name<<" primary edits="<<carried<<" added rows="<<target.rows.size()-base.rows.size()
             <<" applied="<<applied<<" identical="<<duplicates<<"\n";
    return output;
}
}
